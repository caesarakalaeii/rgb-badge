// The screen saver, a name badge: the owner's name stands at the top at all times. Under it All-Chat's mark, a
// soldering iron, the 40C3 logo and one of Caesar's Twitch emotes, with a few words between them. Each
// scene has its own way in (SaverEnter). Top and bottom go to the scene before and after, middle pauses on the scene shown. The pictures are made by host/saver_art.py from
// art/saver/ (art/saver/SOURCE.md says where they come from).
#pragma once
#include <algorithm>
#include "core/badge_app.h"
#include "art/saver_art.h"

constexpr int SAVER_MAX = 2048;                  // LEDs a scene lights at most
constexpr float SAVER_SKIP = 0.5f;               // a scene's way in takes this much of its time when a button asked for it
constexpr float SAVER_STAGGER = 0.45f;           // the share of a swirl over which the particles set off, round the turn
constexpr int SAVER_WEDGES = 24;                 // slices of a turn that particles keep to (saver_order)
constexpr int SAVER_TRAIL = 180;                 // of 256: what is left of an LED's light a frame later (a trail)
constexpr float SAVER_SWIRL = 1.3f;              // radians the swarm turns at most on the way
constexpr float SAVER_SNAKE_S = 6;               // once around All-Chat's infinity, as on allch.at
constexpr float SAVER_PIECE = 0.55f / 4;         // each of the snake's colours: a quarter of 55 % of the path
constexpr float SAVER_SHINE_S = 7, SAVER_SHINE_AT = 1.2f;  // a band of light sweeps the picture now and then
constexpr int SAVER_TOP = 12;                    // the first row of the scenes; the rows above are the name's
constexpr float SAVER_CX = (LED_W - 1) / 2.0f, SAVER_CY = (SAVER_TOP + LED_H - 1) / 2.0f;  // the scenes' middle

// The name: centred if it fits, else it runs through again and again.
constexpr int SAVER_NAME_Y = 1, SAVER_NAME_GAP = 14;  // the gap in LEDs before it comes round again
constexpr float SAVER_NAME_SPEED = 14;                // LEDs a second
inline bool saver_name_at(const char *name, float time, int x, int y) {
  const int chars = (int)strlen(name), w = name_width(chars);
  if (w <= LED_W) return name_lit(name, chars, x - (LED_W - w) / 2, y - SAVER_NAME_Y);
  return name_lit(name, chars, (x + (int)(time * SAVER_NAME_SPEED)) % (w + SAVER_NAME_GAP), y - SAVER_NAME_Y);
}

// How a scene comes in, and the one before it goes.
enum SaverEnter : uint8_t {
  SAVER_BY_SWIRL,   // the LEDs of the one fly as a swirl of particles into the other
  SAVER_BY_CHAT,    // line by line from below, scrolling the last scene away as a chat does
  SAVER_BY_SOLDER,  // the iron comes in and solders the words, which cool from orange
  SAVER_BY_TYPING,  // the last scene closes like an iris onto the logo's eye; then the words are typed
  SAVER_BY_DRIVE,   // drives in from the right, shoving the last scene out, brakes and rocks; its words in tow
};

struct SaverScene {
  const char *name;      // in the settings
  const SaverArt *art;  // a picture, centred across, its top at art_y; or none
  int art_y;
  const char *lines[6];  // words, centred, the first at text_y and each 8 lower; null after the last
  int text_y;
  const uint8_t *colour;  // of the words, in sixteenths of a level
  float hold_s;         // how long the scene is held
  SaverEnter enter;
  float enter_s;        // how long its way in takes
};

const uint8_t SAVER_WHITE[3] = {96, 96, 112}, SAVER_LIME[3] = {96, 176, 0};  // the menu's lime, dimmer
constexpr SaverScene SCENE_ALLCHAT = {"allchat", &SAVER_ALLCHAT, 15, {"ALLCH.AT"}, 56, SAVER_WHITE, 6, SAVER_BY_SWIRL, 2.8f};
constexpr SaverScene SCENE_MOTTO = {"motto", nullptr, 0, {"ONE", "OVERLAY.", "EVERY", "PLATFORM."}, 23, SAVER_WHITE, 4, SAVER_BY_CHAT, 2.4f};  // All-Chat's
constexpr SaverScene SCENE_IRON = {"iron", &SAVER_IRON, 20, {"SOLDER", "WITH ME!"}, 50, SAVER_WHITE, 7, SAVER_BY_SOLDER, 4};
constexpr SaverScene SCENE_LOGO = {"logo", &SAVER_LOGO40C3, SAVER_TOP, {}, 0, nullptr, 11, SAVER_BY_SWIRL, 2.4f};
constexpr SaverScene SCENE_CITIZENS = {"citizens", nullptr, 0, {"40C3", "", "MODEL_", "CITIZENS"}, 23, SAVER_GREEN, 4, SAVER_BY_TYPING, 2.6f};  // 40C3's motto, as in its logo
constexpr SaverScene SCENE_EMOTE = {"emote", &SAVER_EMOTE, 14, {"CAES.AR"}, 57, SAVER_LIME, 6, SAVER_BY_DRIVE, 1.8f};

const SaverScene SAVER_SCENES[] = {
#ifdef BADGE_SELECTED_SCENES
#include "scenes_selected.h"  // written by select_apps.py
#else
    SCENE_ALLCHAT, SCENE_MOTTO, SCENE_IRON, SCENE_LOGO, SCENE_CITIZENS, SCENE_EMOTE,
#endif
};
constexpr int SAVER_BUILT_IN = sizeof SAVER_SCENES / sizeof *SAVER_SCENES;
static_assert(SAVER_BUILT_IN <= LOOK_SCENES, "the settings have no room for more scenes");

// An LED of a scene: where, its colour in sixteenths of a level, and how far along All-Chat's
// infinity it lies (255: not on it), as in saver_art.h; and its place in the scene (saver_order).
struct SaverPoint {
  uint8_t x, y, rgb[3], along;
  uint16_t order;
};

constexpr int SAVER_LINES = 5, SAVER_LINE_MAX = 10;
struct SaverApp {
  SaverPoint pts[2][SAVER_MAX];  // the scene left and the scene coming (or held)
  int n[2];
  int wedge[2][SAVER_WEDGES + 1];  // where each slice of the turn begins in pts (saver_order)
  int from;                      // which of pts is the scene left
  int left, scene;               // the scene left, and the scene coming or held
  float morph, morph_s;          // 0 to 1 through the scene's way in, and how long it takes; 1 once held
  float swirl;                   // 0 to 1 through the swirl, if that is the way in
  float time, left_time;         // in the scene coming or held; in the scene left when it was left
  float waited;                  // held so far, not counting a pause
  float turn;                    // this swirl's way round: +1 or -1
  bool paused;
  float name_t;                  // seconds the name has run
  BadgeLook look;                // the look the list was made from
  SaverScene list[LOOK_SCENES];  // the scenes shown, in their order
  char words[LOOK_SCENES][SAVER_LINES][SAVER_LINE_MAX + 1];  // the lines of the owner's texts
  int count;
  uint16_t sum[LED_H][LED_W][3];  // the swirl's light, in sixteenths of a level
};

// The 3 by 5 font, with the underscore of 40C3's "MODEL_".
inline uint16_t saver_glyph(char c) { return c == '_' ? 07 : badge_glyph(c); }

// Where a point lies around the scenes' middle: which of SAVER_WEDGES slices of a turn (times 128),
// then how far out. The scenes are kept in this order, so that a particle flies to the same part of
// the next scene, from the inside to the inside and the outside to the outside.
inline uint16_t saver_order(int x, int y) {
  int dx = 2 * x - (LED_W - 1), dy = 2 * y - (SAVER_TOP + LED_H - 1), far = abs(dx) + abs(dy);  // odd, so never both 0
  float t = (float)dy / far;                                                         // an angle, 0 to 4 for a turn but cheaper
  float angle = dx >= 0 ? (dy >= 0 ? t : 4 + t) : 2 - t;
  return (int)(angle * SAVER_WEDGES / 4) << 7 | far;
}

// A scene's LEDs into pts, in saver_order, and where each slice begins; returns how many.
inline int saver_build(SaverPoint *pts, int wedge[SAVER_WEDGES + 1], const SaverScene &s) {
  int n = 0;
  if (s.art)
    for (int i = 0; i < s.art->n && n < SAVER_MAX; i++) {
      const uint8_t *l = s.art->leds + 6 * i;
      int x = l[0] + (LED_W - s.art->w) / 2, y = l[1] + s.art_y;
      pts[n++] = {(uint8_t)x, (uint8_t)y, {l[2], l[3], l[4]}, l[5], saver_order(x, y)};
    }
  for (int k = 0; k < 5 && s.lines[k]; k++)
    for (int i = 0, x0 = (LED_W - badge_text_width(s.lines[k])) / 2; s.lines[k][i]; i++)
      for (int b = 0; b < 15; b++)
        if (saver_glyph(s.lines[k][i]) >> (14 - b) & 1 && n < SAVER_MAX) {
          int x = x0 + 4 * i + b % 3, y = s.text_y + 8 * k + b / 3;
          pts[n++] = {(uint8_t)x, (uint8_t)y, {s.colour[0], s.colour[1], s.colour[2]}, 255, saver_order(x, y)};
        }
  std::sort(pts, pts + n, [](const SaverPoint &a, const SaverPoint &b) { return a.order < b.order; });
  for (int k = 0, i = 0; k <= SAVER_WEDGES; k++) {
    while (i < n && pts[i].order >> 7 < k) i++;
    wedge[k] = i;
  }
  return n;
}

// What moves in a scene at a time: the head of All-Chat's snake (0 to 1 along its infinity) and the
// band of shine (where x + y / 2 is that).
// The 40C3 logo has waves of light from its eye instead: `wave` is how far out the wave is, or below 0.
struct SaverLook {
  float head, band, wave;
};
constexpr float SAVER_EYE_X = 19.5f, SAVER_EYE_Y = SAVER_TOP + 15.5f, SAVER_EYE_R = 6.2f;  // the hole in the logo's eye
constexpr float SAVER_EYE_AT = 1;  // the logo stands still for so long, then its eye wakes
inline SaverLook saver_look(const SaverScene &s, float t) {
  float head = fmodf(t / SAVER_SNAKE_S, 1);
  if (s.art == &SAVER_LOGO40C3) return {head, -1000, t < SAVER_EYE_AT ? -1000 : fmodf(t - SAVER_EYE_AT, 2.5f) * 24};
  return {head, (fmodf(t, SAVER_SHINE_S) - SAVER_SHINE_AT) * 60 - 10, -1000};
}

// A point's colour, in sixteenths of a level: the snake's on the infinity, as it runs; elsewhere the
// picture's own, the shine passing over it.
inline void saver_colour(const SaverPoint &p, const SaverLook &look, float out[3]) {
  if (p.along < 255) {
    float w = look.head + SAVER_PIECE - p.along / 255.0f + 1;
    int k = (int)((w - (int)w) / SAVER_PIECE);
    const uint8_t *c = k < 4 ? SAVER_SNAKE[k] : SAVER_TRACK;
    for (int i = 0; i < 3; i++) out[i] = c[i] * (p.rgb[0] / 255.0f);
    return;
  }
  float shine = 1 + 0.6f * fmaxf(0, 1 - fabsf(look.band - (p.x + 0.5f * p.y)) / 4);
  if (look.wave >= 0) {
    float dx = p.x - SAVER_EYE_X, dy = p.y - SAVER_EYE_Y;
    shine += 0.9f * fmaxf(0, 1 - fabsf(look.wave - sqrtf(dx * dx + dy * dy)) / 5);
  }
  for (int i = 0; i < 3; i++) out[i] = p.rgb[i] * shine;
}

inline uint8_t saver_level(float sixteenths) {
  int v = (int)(sixteenths / 16 + 0.5f);
  return v > LED_MAX_LEVEL ? LED_MAX_LEVEL : v;
}

// An LED at least as bright as rgb: what is left of the last frame (its trail) or the new light.
inline void saver_put(BadgeGrb grb, int x, int y, const uint8_t rgb[3]) {
  const uint8_t *was = led_pixel(grb, x, y);
  uint8_t c[3] = {was[1] > rgb[0] ? was[1] : rgb[0], was[0] > rgb[1] ? was[0] : rgb[1], was[2] > rgb[2] ? was[2] : rgb[2]};
  led_set(grb, x, y, c);
}

inline const SaverScene &saver_scene(const SaverApp &a, int i) { return a.list[i]; }

inline void saver_go(SaverApp &a, int scene, float pace = 1) {
  a.from ^= 1;  // the scene coming (or held) is now the one left
  a.left_time = a.time, a.left = a.scene;
  a.scene = (scene + a.count) % a.count;
  a.n[a.from ^ 1] = saver_build(a.pts[a.from ^ 1], a.wedge[a.from ^ 1], saver_scene(a, a.scene));
  a.morph = 0, a.morph_s = saver_scene(a, a.scene).enter_s * pace, a.time = 0, a.waited = 0, a.turn = -a.turn;
}

// The owner's text as a scene: its words, as many to a line as fit.
inline SaverScene saver_text(char lines[SAVER_LINES][SAVER_LINE_MAX + 1], const char *text, bool typed) {
  int n = 0;
  memset(lines, 0, SAVER_LINES * sizeof *lines);
  while (*text && n < SAVER_LINES) {
    int left = (int)strlen(text), take = left;
    if (left > SAVER_LINE_MAX) {
      take = SAVER_LINE_MAX;
      while (take > 0 && text[take] != ' ') take--;
      if (!take) take = SAVER_LINE_MAX;  // a word too long for a line
    }
    memcpy(lines[n++], text, take);
    text += take;
    while (*text == ' ') text++;
  }
  SaverScene s = {"", nullptr, 0, {}, SAVER_TOP + (LED_H - SAVER_TOP - 8 * n) / 2, SAVER_WHITE, 5, SAVER_BY_CHAT, 2.4f};
  if (typed) s.enter = SAVER_BY_TYPING, s.enter_s = 2.6f;
  for (int i = 0; i < n; i++) s.lines[i] = lines[i];
  return s;
}

inline void saver_load(SaverApp &a, const BadgeLook &look) {
  memset(a.wedge, 0, sizeof a.wedge);
  a.look = look, a.count = 0, a.n[0] = a.n[1] = 0, a.scene = a.left = 0, a.morph = 1;
  auto add = [&](const SaverScene &s) {
    a.list[a.count] = s;
    if (look.hold_s) a.list[a.count].hold_s = look.hold_s;
    a.count++;
  };
  if (!look.chosen)
    for (const SaverScene &s : SAVER_SCENES) add(s);
  for (int i = 0; look.chosen && i < look.scene_n; i++) {
    const LookScene &want = look.scenes[i];
    if (!want.on) continue;
    if (!want.art[0]) {
      if (want.text[0]) add(saver_text(a.words[a.count], want.text, a.count & 1));
      continue;
    }
    for (const SaverScene &s : SAVER_SCENES)
      if (!strcmp(s.name, want.art)) add(s);
  }
  if (a.count) saver_go(a, 0);  // out of nothing: the scene left has no points
}

inline void saver_app_start(void *state, uint32_t) {
  SaverApp &a = *(SaverApp *)state;
  a.turn = 1;
  saver_load(a, BADGE_DEFAULT_LOOK);
}

// A particle's light spread over the four LEDs around where it is.
inline void saver_splat(SaverApp &a, float x, float y, const float c[3]) {
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = x - x0, fy = y - y0;
  for (int k = 0; k < 4; k++) {
    int px = x0 + (k & 1), py = y0 + (k >> 1);
    if (px < 0 || px >= LED_W || py < SAVER_TOP || py >= LED_H) continue;
    float w = (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy);
    for (int i = 0; i < 3; i++) {
      int v = a.sum[py][px][i] + (int)(c[i] * w + 0.5f);
      a.sum[py][px][i] = v > 65535 ? 65535 : v;
    }
  }
}

// A particle from point pa of the scene left to pb of the one coming (either may be none: the
// middle, dark), setting off at `leave` of the swirl; drawn into sum. `own_a` and `own_b` say whether
// the points are the particle's own or shared with others, from which it fades in or out on the way.
inline void saver_particle(SaverApp &a, const SaverPoint *pa, bool own_a, const SaverPoint *pb, bool own_b, float leave,
                           const SaverLook looks[2], float light) {
  float p = (a.swirl - SAVER_STAGGER * leave) / (1 - SAVER_STAGGER);
  p = p < 0 ? 0 : p > 1 ? 1 : p;
  float e = p * p * (3 - 2 * p), mid = 4 * e * (1 - e);
  float alpha = (pa && own_a ? 1 - e : 0) + (pb && own_b ? e : 0);
  if (alpha <= 0) return;
  float ca[3] = {0, 0, 0}, cb[3] = {0, 0, 0};
  if (pa) saver_colour(*pa, looks[0], ca);
  if (pb) saver_colour(*pb, looks[1], cb);
  float ax = pa ? pa->x - SAVER_CX : 0, ay = pa ? pa->y - SAVER_CY : 0, bx = pb ? pb->x - SAVER_CX : 0, by = pb ? pb->y - SAVER_CY : 0;
  float x = ax + (bx - ax) * e, y = ay + (by - ay) * e;
  float f = a.turn * SAVER_SWIRL * mid, f2 = f * f;  // turned about the middle by f: sine and cosine, a few terms
  float co = 1 - f2 / 2 + f2 * f2 / 24, si = f * (1 - f2 / 6 + f2 * f2 / 120);
  float c[3];
  for (int k = 0; k < 3; k++) c[k] = (ca[k] + (cb[k] - ca[k]) * e) * alpha * light;
  saver_splat(a, SAVER_CX + x * co - y * si, SAVER_CY + x * si + y * co, c);
}

// The swirl, slice by slice of the turn: in a slice with nA points in the scene left and nB in the
// one coming, particle j of N = max(nA, nB) flies from point j * nA / N to point j * nB / N, the
// inner ones to the inner ones. They set off one slice after the other, a little at random.
inline void saver_swirl(SaverApp &a, float light) {
  const SaverPoint *A = a.pts[a.from], *B = a.pts[a.from ^ 1];
  const int *wa = a.wedge[a.from], *wb = a.wedge[a.from ^ 1];
  const SaverLook looks[2] = {saver_look(saver_scene(a, a.left), a.left_time), saver_look(saver_scene(a, a.scene), 0)};  // the scene left as it was left; the next as it will begin
  memset(a.sum, 0, sizeof a.sum);
  for (int k = 0; k < SAVER_WEDGES; k++) {
    int na = wa[k + 1] - wa[k], nb = wb[k + 1] - wb[k], n = na > nb ? na : nb;
    for (int j = 0; j < n; j++) {
      uint32_t h = (k << 12 | j) * 2654435761u;
      int ia = j * na / n, ib = j * nb / n;
      saver_particle(a, na ? A + wa[k] + ia : nullptr, j == 0 || (j - 1) * na / n != ia,
                     nb ? B + wb[k] + ib : nullptr, j == 0 || (j - 1) * nb / n != ib,
                     0.8f * (k + (float)j / n) / SAVER_WEDGES + 0.2f * (h >> 24) / 255.0f, looks, light);
    }
  }
}

// Smoke from the soldering iron's tip: puffs that rise, sway and thin out, coming in once the iron is held.
inline void saver_smoke(const SaverApp &a, const SaverScene &s, float light, BadgeGrb grb) {
  const float tip_x = SAVER_IRON_TIP_X + (LED_W - s.art->w) / 2, tip_y = SAVER_IRON_TIP_Y + s.art_y - 1;
  const float rise = tip_y - SAVER_TOP;
  for (int k = 0; k < 12; k++) {
    float age = a.time / 3 - k / 12.0f;  // of a puff's life of 3 s
    if (age < 0) continue;
    age -= (int)age;
    float x = tip_x + 3 * age * sinf(age * 7 + a.time * 0.8f), y = tip_y - rise * age;
    float g = 9 * (1 - age) * light;
    int x0 = (int)floorf(x), y0 = (int)floorf(y);
    if (y0 < SAVER_TOP) continue;
    uint8_t c0[3], c1[3];
    for (int i = 0; i < 3; i++) c0[i] = (uint8_t)(g * (1 - (x - x0)) + 0.5f), c1[i] = (uint8_t)(g * (x - x0) + 0.5f);
    if (x0 >= 0 && x0 < LED_W) saver_put(grb, x0, y0, c0);
    if (x0 + 1 >= 0 && x0 + 1 < LED_W) saver_put(grb, x0 + 1, y0, c1);
  }
}

// The 40C3 logo's eye: a pupil that looks around, and lids that close over it now and then.
inline void saver_eye(float t, float light, BadgeGrb grb) {
  static const int8_t GAZE[][2] = {{0, 0}, {-3, 0}, {-3, 0}, {3, 0}, {2, 2}, {0, -2}, {0, 0}, {0, 2}};  // where, 1.2 s each
  constexpr int GAZES = sizeof GAZE / sizeof *GAZE;
  t -= SAVER_EYE_AT;
  if (t < 0) return;
  int k = (int)(t / 1.2f);
  float move = fminf(1, (t - k * 1.2f) / 0.2f), in = fminf(1, t / 0.4f);
  const int8_t *to = GAZE[k % GAZES], *was = GAZE[k ? (k - 1) % GAZES : 0];
  float px = SAVER_EYE_X + was[0] + (to[0] - was[0]) * move, py = SAVER_EYE_Y + was[1] + (to[1] - was[1]) * move;
  float lid = fmaxf(0, 1 - fabsf(fmodf(t, 3.1f) - 2.8f) / 0.2f);  // 1: shut
  float open = SAVER_EYE_R * (1 - lid);
  for (int y = (int)(SAVER_EYE_Y - SAVER_EYE_R); y <= SAVER_EYE_Y + SAVER_EYE_R; y++)
    for (int x = (int)(SAVER_EYE_X - SAVER_EYE_R); x <= SAVER_EYE_X + SAVER_EYE_R; x++) {
      float ex = x - SAVER_EYE_X, ey = y - SAVER_EYE_Y, dx = x - px, dy = y - py;
      if (ex * ex + ey * ey > SAVER_EYE_R * SAVER_EYE_R) continue;
      float g = fabsf(ey) > open ? 1 : 1.7f * in * badge_clamp(3 - sqrtf(dx * dx + dy * dy), 0, 1);
      uint8_t c[3];
      for (int i = 0; i < 3; i++) c[i] = saver_level(SAVER_GREEN[i] * g * light);
      saver_put(grb, x, y, c);
    }
}

// Draws a scene's points, each as `at` has it: at(p, x, y, c) may move the point and change its
// colour (sixteenths of a level), or return false to leave it out.
template <class At>
inline void saver_draw(const SaverApp &a, int which, const SaverLook &look, float light, BadgeGrb grb, At at) {
  for (int i = 0; i < a.n[which]; i++) {
    const SaverPoint &p = a.pts[which][i];
    int x = p.x, y = p.y;
    float c[3];
    saver_colour(p, look, c);
    if (!at(p, x, y, c) || x < 0 || x >= LED_W || y < SAVER_TOP || y >= LED_H) continue;
    uint8_t l[3] = {saver_level(c[0] * light), saver_level(c[1] * light), saver_level(c[2] * light)};
    saver_put(grb, x, y, l);
  }
}

inline float saver_ease(float p) { return p = badge_clamp(p, 0, 1), p * p * (3 - 2 * p); }
inline int saver_round(float v) { return (int)floorf(v + 0.5f); }

// Which character of a scene's words a point belongs to, counted through all its lines; -1: the
// picture. The words are always below the picture.
inline int saver_char(const SaverScene &s, const SaverPoint &p) {
  if (!s.colour || p.y < s.text_y) return -1;
  int line = (p.y - s.text_y) / 8, n = 0;
  for (int k = 0; k < line; k++) n += strlen(s.lines[k]);
  return n + (p.x - (LED_W - badge_text_width(s.lines[line])) / 2) / 4;
}
inline int saver_chars(const SaverScene &s) {
  int n = 0;
  for (int k = 0; k < 5 && s.lines[k]; k++) n += strlen(s.lines[k]);
  return n;
}
// The top left of character i.
inline void saver_char_at(const SaverScene &s, int i, int &x, int &y) {
  int k = 0;
  for (; s.lines[k + 1] && i >= (int)strlen(s.lines[k]); k++) i -= strlen(s.lines[k]);
  x = (LED_W - badge_text_width(s.lines[k])) / 2 + 4 * i, y = s.text_y + 8 * k;
}

// The emote's car, t seconds after it came into view: how far right of its place, and its bumping.
constexpr float SAVER_BRAKED = 0.2618f;  // when it first reaches its place (then overshoots): cos(6 t) == 0
inline float saver_car(float t) { return t < 0 ? LED_W : LED_W * expf(-4 * t) * cosf(6 * t); }
inline int saver_bump(float t, float size) { return saver_round(size * sinf(50 * t)); }

// A frame of the way in of the scene coming, a.morph of the way.
inline void saver_enter(SaverApp &a, float light, BadgeGrb grb) {
  const SaverScene &s = saver_scene(a, a.scene), &old = saver_scene(a, a.left);
  const int A = a.from, B = a.from ^ 1;
  const SaverLook was = saver_look(old, a.left_time), look = saver_look(s, 0);
  const float t = a.morph;
  switch (s.enter) {
    case SAVER_BY_SWIRL: {
      a.swirl = t;
      if (old.enter == SAVER_BY_DRIVE) {  // a car does not dissolve: it backs up a little and drives off
        const float q = t / 0.3f;
        if (q < 1) {
          const int dx = saver_round(20 * q - 66 * q * q), dy = saver_bump(q * 0.8f, 1);
          saver_draw(a, A, was, light, grb, [&](const SaverPoint &, int &x, int &y, float *) { return x += dx, y += dy, true; });
          return;
        }
        a.n[A] = 0, memset(a.wedge[A], 0, sizeof a.wedge[A]);  // the swirl then comes out of the dark
        a.swirl = 0.12f + 0.88f * (t - 0.3f) / 0.7f;  // its first, dark moments skipped
      }
      saver_swirl(a, light);
      for (int y = SAVER_TOP; y < LED_H; y++)
        for (int x = 0; x < LED_W; x++) {
          uint8_t c[3] = {saver_level(a.sum[y][x][0]), saver_level(a.sum[y][x][1]), saver_level(a.sum[y][x][2])};
          saver_put(grb, x, y, c);
        }
      return;
    }
    case SAVER_BY_CHAT: {
      const int rows = LED_H - SAVER_TOP, lines = 4;
      const float u = t * lines;
      const int up = saver_round(rows * ((int)u + saver_ease((u - (int)u) / 0.6f)) / lines);
      saver_draw(a, A, was, light, grb, [&](const SaverPoint &, int &, int &y, float *) { return y -= up, true; });
      saver_draw(a, B, look, light, grb, [&](const SaverPoint &, int &, int &y, float *) { return y += rows - up, true; });
      return;
    }
    case SAVER_BY_SOLDER: {
      const float in = 0.2f, done = 0.85f;  // the iron is at the first character; at the last
      saver_draw(a, A, was, light * fmaxf(0, 1 - t / in), grb, [](const SaverPoint &, int &, int &, float *) { return true; });
      const int chars = saver_chars(s);
      const float at = badge_clamp((t - in) / (done - in), 0, 1) * (chars - 1);  // the character it is at
      int x0, y0, x1, y1;
      saver_char_at(s, (int)at, x0, y0);
      saver_char_at(s, (int)at + 1 < chars ? (int)at + 1 : chars - 1, x1, y1);
      const float tip_x = SAVER_IRON_TIP_X + (LED_W - s.art->w) / 2, tip_y = SAVER_IRON_TIP_Y + s.art_y;
      const float k = at - (int)at, home = saver_ease((t - done) / (1 - done)), far = 45 * (1 - saver_ease(t / in));
      const float ix = (x0 + (x1 - x0) * k + 1 - tip_x) * (1 - home) + 0.79f * far;  // it comes along its own axis
      const float iy = (y0 + (y1 - y0) * k + 2 - tip_y) * (1 - home) - 0.61f * far;
      const int dx = saver_round(ix), dy = saver_round(iy);
      saver_draw(a, B, look, light, grb, [&](const SaverPoint &p, int &x, int &y, float *c) {
        const int i = saver_char(s, p);
        if (i < 0) return x += dx, y += dy, true;
        const float age = (t - in) - i * (done - in) / (chars - 1);  // since it was soldered
        if (t < in || age < 0) return false;
        static const float HOT[3] = {255, 110, 0};
        const float cool = fminf(1, age / 0.15f);
        for (int j = 0; j < 3; j++) c[j] = HOT[j] + (c[j] - HOT[j]) * cool;
        return true;
      });
      return;
    }
    case SAVER_BY_TYPING: {
      const float shut = 0.3f, r = 48 * (1 - t / shut);  // the iris
      if (r > 0) {
        saver_draw(a, A, was, light, grb, [&](const SaverPoint &p, int &, int &, float *) {
          const float dx = p.x - SAVER_EYE_X, dy = p.y - SAVER_EYE_Y;
          return dx * dx + dy * dy < r * r;
        });
        return;
      }
      const int chars = saver_chars(s), typed = (int)((t - shut) / (0.92f - shut) * chars);
      saver_draw(a, B, look, light, grb, [&](const SaverPoint &p, int &, int &, float *) { return saver_char(s, p) < typed; });
      if (typed < chars) {  // the cursor
        int x, y;
        saver_char_at(s, typed, x, y);
        uint8_t c[3];
        for (int j = 0; j < 3; j++) c[j] = saver_level(s.colour[j] * light);
        for (int j = 0; j < 15; j++) saver_put(grb, x + j % 3, y + j / 3, c);
      }
      return;
    }
    case SAVER_BY_DRIVE: {
      const float now = t * s.enter_s, shake = 2.2f * expf(-1.6f * now);
      const int dx = saver_round(saver_car(now)), tow = saver_round(saver_car(now - 0.2f)), dy = saver_bump(now, shake);
      if (now < SAVER_BRAKED)
        saver_draw(a, A, was, light, grb, [&](const SaverPoint &, int &x, int &, float *) { return x += dx - LED_W, true; });
      saver_draw(a, B, look, light, grb, [&](const SaverPoint &p, int &x, int &y, float *) {
        if (saver_char(s, p) < 0) x += dx, y += dy;
        else x += tow;
        return true;
      });
      return;
    }
  }
}

// Who came by, over the scene: a box with a word and a name.
constexpr int SAVER_BOX_Y = 28, SAVER_BOX_H = 19;
inline void saver_meet(const Meet &m, float light, BadgeGrb grb) {
  if (m.event != MEET_ARRIVED && m.event != MEET_HIGH_FIVE) return;
  const char *word = m.event == MEET_HIGH_FIVE ? "HIGH FIVE" : "HELLO";
  static const uint8_t DARK[3] = {0, 0, 0}, GREEN[3] = {3, 7, 2}, WHITE[3] = {6, 6, 7};
  uint8_t edge[3];
  badge_colour(light, GREEN, edge);
  for (int y = 0; y < SAVER_BOX_H; y++)
    for (int x = 0; x < LED_W; x++) led_set(grb, x, SAVER_BOX_Y + y, y == 0 || y == SAVER_BOX_H - 1 ? edge : DARK);
  badge_text(grb, (LED_W - badge_text_width(word)) / 2, SAVER_BOX_Y + 3, word, edge);
  badge_centre(grb, SAVER_BOX_Y + 11, m.event_name, WHITE, light, m.event_t);
}

inline void saver_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  SaverApp &a = *(SaverApp *)state;
  if (memcmp(&a.look, f.look, sizeof a.look)) saver_load(a, *f.look);
  if (f.pressed & BADGE_MIDDLE) a.paused = !a.paused;
  if (a.count && f.pressed & BADGE_TOP) saver_go(a, a.scene - 1, SAVER_SKIP);
  if (a.count && f.pressed & BADGE_BOTTOM) saver_go(a, a.scene + 1, SAVER_SKIP);
  if (a.count > 1 && a.morph >= 1 && !a.paused && a.waited > saver_scene(a, a.scene).hold_s) saver_go(a, a.scene + 1);
  for (int lane = 0; lane < LANES; lane++)  // the last frame fades: what moves leaves a short trail
    for (int i = 0; i < LANE_LEDS * 3; i++) grb[lane][i] = grb[lane][i] * SAVER_TRAIL >> 8;
  if (a.morph < 1 && (a.morph += f.dt / a.morph_s) >= 1) a.morph = 1, a.time = 0;
  if (a.morph < 1) {
    saver_enter(a, f.light, grb);
  } else if (a.count) {
    a.time += f.dt;
    if (!a.paused) a.waited += f.dt;
    saver_draw(a, a.from ^ 1, saver_look(saver_scene(a, a.scene), a.time), f.light, grb,
               [](const SaverPoint &, int &, int &, float *) { return true; });
    if (saver_scene(a, a.scene).art == &SAVER_IRON) saver_smoke(a, saver_scene(a, a.scene), f.light, grb);
    if (saver_scene(a, a.scene).art == &SAVER_LOGO40C3) saver_eye(a.time, f.light, grb);
  }
  uint8_t name[3];
  look_sixteenths(a.look.name_rgb, name);
  for (uint8_t &c : name) c = saver_level(c * f.light);
  const uint8_t dark[3] = {0, 0, 0};
  for (int y = 0; y < SAVER_TOP; y++)  // last, over whatever was there
    for (int x = 0; x < LED_W; x++) led_set(grb, x, y, saver_name_at(f.name, a.name_t, x, y) ? name : dark);
  a.name_t += f.dt;
  if (f.meet) saver_meet(*f.meet, f.light, grb);
  if (a.paused) {  // two dim bars in the bottom right corner
    static const uint8_t GREY[3] = {2, 2, 2};
    for (int y = LED_H - 4; y < LED_H - 1; y++) led_set(grb, LED_W - 4, y, GREY), led_set(grb, LED_W - 2, y, GREY);
  }
}

constexpr BadgeApp APP_SAVER = {"SAVER", BADGE_SHOW, sizeof(SaverApp), true, saver_app_start, saver_app_frame};
