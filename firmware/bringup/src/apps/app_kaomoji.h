// Kaomoji: text faces like (◕‿◕) drawn across the whole matrix, alive. The
// mood is the mascot's (src/effects/mascot.h): tilt, shaking, a bang, music and
// lying still move it, and the face turns on the same springy neck to stay
// level. Each mood has its face, and the calm one changes now and then. The
// top button cheers it up and the bottom one makes it grumpy, more so when
// pressed again soon; the middle one changes the colours. The owner's name
// stands at the top, in the screen saver's letters. It also sees other
// badges (src/core/meet.h): it perks up, blushes when they are close, cheers at a high
// five and is sad when they go.
#pragma once
#include "apps/app_saver.h"  // saver_name_at()
#include "core/badge_app.h"
#include "effects/mascot.h"

// The face is drawn from shapes given by their distance from a point (less
// than 0 inside), in a frame of their own that is moved, turned and squashed
// onto the matrix. Each LED takes the share of a shape that covers it, so
// the face moves smoothly by less than an LED.
struct KaoPen {
  float ox, oy;  // where the frame's (0, 0) falls on the matrix, in LEDs
  float m[4];    // the frame's x axis on the matrix is (m[0], m[2]), its y axis (m[1], m[3])
  float a;       // how strongly it draws, 0 .. 1
};

// A pen for a part at (x, y) of p's frame, turned clockwise by angle, stretched by sx and sy, drawing a times as strongly.
inline KaoPen kao_pen(const KaoPen &p, float x, float y, float angle = 0, float sx = 1, float sy = 1, float a = 1) {
  float c = cosf(angle), s = sinf(angle);
  return {p.ox + p.m[0] * x + p.m[1] * y, p.oy + p.m[2] * x + p.m[3] * y,
          {(p.m[0] * c + p.m[1] * s) * sx, (p.m[1] * c - p.m[0] * s) * sy, (p.m[2] * c + p.m[3] * s) * sx, (p.m[3] * c - p.m[2] * s) * sy},
          p.a * a};
}

// Paints the rectangle (x0, y0) .. (x1, y1) of the pen's frame into a layer of
// coverage (0 .. 1 per LED): dist(x, y) is the shape's distance there.
template <class Dist>
inline void kao_paint(float *layer, const KaoPen &p, float x0, float y0, float x1, float y1, Dist dist) {
  float det = p.m[0] * p.m[3] - p.m[1] * p.m[2];
  if (fabsf(det) < 1e-3f || p.a <= 0) return;
  float lo_x = 1e9f, hi_x = -1e9f, lo_y = 1e9f, hi_y = -1e9f;
  for (int corner = 0; corner < 4; corner++) {
    float x = corner & 1 ? x1 : x0, y = corner & 2 ? y1 : y0;
    float mx = p.ox + p.m[0] * x + p.m[1] * y, my = p.oy + p.m[2] * x + p.m[3] * y;
    lo_x = fminf(lo_x, mx), hi_x = fmaxf(hi_x, mx), lo_y = fminf(lo_y, my), hi_y = fmaxf(hi_y, my);
  }
  int ax = (int)fmaxf(lo_x - 1, 0), bx = (int)fminf(hi_x + 1, LED_W - 1);
  int ay = (int)fmaxf(lo_y - 1, 0), by = (int)fminf(hi_y + 1, LED_H - 1);
  float i0 = p.m[3] / det, i1 = -p.m[1] / det, i2 = -p.m[2] / det, i3 = p.m[0] / det, k = sqrtf(fabsf(det));
  for (int y = ay; y <= by; y++)
    for (int x = ax; x <= bx; x++) {
      float dx = x + 0.5f - p.ox, dy = y + 0.5f - p.oy;
      float c = fminf(0.5f - k * dist(i0 * dx + i1 * dy, i2 * dx + i3 * dy), 1) * p.a;
      float &v = layer[y * LED_W + x];
      if (c > v) v = c;
    }
}

inline float kao_len(float x, float y) { return sqrtf(x * x + y * y); }

// A stroke from (ax, ay) to (bx, by) with round ends, r thick each way.
inline void kao_line(float *l, const KaoPen &p, float ax, float ay, float bx, float by, float r = 1) {
  float dx = bx - ax, dy = by - ay, inv = 1 / (dx * dx + dy * dy + 1e-6f);
  kao_paint(l, p, fminf(ax, bx) - r, fminf(ay, by) - r, fmaxf(ax, bx) + r, fmaxf(ay, by) + r, [=](float x, float y) {
    float t = mascot_clamp(((x - ax) * dx + (y - ay) * dy) * inv, 0, 1);
    return kao_len(x - ax - t * dx, y - ay - t * dy) - r;
  });
}
// Strokes through n points, given as x, y pairs.
inline void kao_lines(float *l, const KaoPen &p, const float *xy, int n, float r = 1) {
  for (int i = 0; i + 1 < n; i++) kao_line(l, p, xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], r);
}
inline void kao_disc(float *l, const KaoPen &p, float x, float y, float radius) {
  kao_paint(l, p, x - radius, y - radius, x + radius, y + radius, [=](float u, float v) { return kao_len(u - x, v - y) - radius; });
}
inline void kao_ring(float *l, const KaoPen &p, float x, float y, float radius, float r = 0.8f) {
  kao_paint(l, p, x - radius - r, y - radius - r, x + radius + r, y + radius + r,
            [=](float u, float v) { return fabsf(kao_len(u - x, v - y) - radius) - r; });
}
// The part of a ring about (x, y) within `half` radians either side of
// straight down (a smile), turned clockwise by `turn`.
inline void kao_arc(float *l, const KaoPen &p, float x, float y, float radius, float half, float turn = 0, float r = 1) {
  float s = sinf(half), c = cosf(half), w = half < MASCOT_PI / 2 ? radius * s + r : radius + r;
  kao_paint(l, kao_pen(p, x, y, turn), -w, half < MASCOT_PI / 2 ? radius * c - r : -radius - r, w, radius + r, [=](float u, float v) {
    u = fabsf(u);
    return (c * u > s * v ? kao_len(u - s * radius, v - c * radius) : fabsf(kao_len(u, v) - radius)) - r;
  });
}

// The parts a face is made of. Eyes are drawn as the left one and mirrored for the right.
enum : uint8_t { KE_ROUND, KE_DOT, KE_SMALL, KE_SPIRAL, KE_HAPPY, KE_SHUT, KE_SQUINT, KE_LINES, KE_HEART, KE_CRY, KE_ANGRY };
enum : uint8_t { KM_SMILE, KM_FLAT, KM_BOX, KM_OPEN, KM_CAT, KM_O, KM_WAVY, KM_POUT };
enum : uint8_t { KA_NONE, KA_CHEER, KA_FLAIL, KA_DANCE };
enum : uint16_t { KX_MARKS = 1, KX_SWEAT = 2, KX_TABLE = 4, KX_NOTES = 8, KX_Z = 16, KX_ZZZ = 32,
                  KX_SPARKLE = 64, KX_HEARTS = 128, KX_TEARS = 256, KX_ANGER = 512, KX_BLUSH = 1024 };
struct KaoFace {
  uint8_t eye, mouth, arms;
  uint16_t extras;
};
enum : uint8_t { KF_CALM, KF_CUTE, KF_SMILE, KF_SHOCK, KF_STRAIN, KF_PANIC, KF_DIZZY, KF_GROOVE,
                 KF_DROWSY, KF_ASLEEP, KF_HAPPY, KF_LOVE, KF_GRUMPY, KF_SAD, KF_COUNT };
constexpr KaoFace KAO_FACES[KF_COUNT] = {
    {KE_ROUND, KM_SMILE, KA_NONE, 0},                     // (◕‿◕)
    {KE_DOT, KM_CAT, KA_NONE, 0},                         // (・ω・)
    {KE_HAPPY, KM_SMILE, KA_NONE, KX_BLUSH},              // (^‿^)
    {KE_SMALL, KM_BOX, KA_NONE, KX_MARKS},                // (°□°) !!
    {KE_SQUINT, KM_WAVY, KA_NONE, KX_SWEAT},              // (>﹏<)
    {KE_SMALL, KM_BOX, KA_FLAIL, KX_TABLE},               // (ノ°□°)ノ︵ ┻━┻
    {KE_SPIRAL, KM_FLAT, KA_NONE, 0},                     // (@_@)
    {KE_DOT, KM_O, KA_DANCE, KX_NOTES},                   // ♪(┌・。・)┌
    {KE_LINES, KM_FLAT, KA_NONE, KX_Z},                   // (=_=) z
    {KE_SHUT, KM_FLAT, KA_NONE, KX_ZZZ},                  // (－_－) zzZ
    {KE_SQUINT, KM_OPEN, KA_CHEER, KX_SPARKLE},           // ＼(>▽<)／
    {KE_HEART, KM_SMILE, KA_NONE, KX_HEARTS | KX_BLUSH},  // (♥‿♥)
    {KE_ANGRY, KM_POUT, KA_NONE, KX_ANGER},               // (｀^´)
    {KE_CRY, KM_WAVY, KA_NONE, KX_TEARS},                 // (╥﹏╥)
};
// The mascot's moods (MM_*) as faces; calm has a few.
constexpr uint8_t KAO_MOOD_FACE[MM_COUNT] = {KF_CALM, KF_SHOCK, KF_STRAIN, KF_PANIC, KF_DIZZY, KF_GROOVE, KF_DROWSY, KF_ASLEEP};

// Colour themes, LED levels at f.light 1: the face, and the small things about it.
// A face colour of all 0 is a rainbow.
constexpr int KAO_THEMES = LOOK_THEMES;
constexpr uint8_t KAO_THEME[KAO_THEMES][2][3] = {
    {{9, 16, 0}, {16, 5, 0}},    // lime and orange: Caesar's
    {{0, 11, 16}, {16, 2, 9}},   // cyan and pink
    {{16, 3, 10}, {3, 12, 16}},  // pink and sky blue
    {{16, 8, 0}, {9, 16, 0}},    // amber and lime
    {{0, 0, 0}, {12, 12, 12}},   // rainbow and white
};

constexpr float KAO_X = 20, KAO_Y = 42;  // the face's middle on the matrix, low enough to leave the top to the name
constexpr float KAO_TALL = 1.3f;         // the face's frame is taller than wide: the matrix is
constexpr float KAO_SWAP_S = 0.16f;      // a change of face: squashed flat and back
constexpr float KAO_POKE_S = 3;          // how long a poke's face stays

struct KaoApp {
  Mascot m;
  MascotEar ear;
  uint8_t shown;           // the face on show (KF_*)
  uint8_t calm;            // which calm face, for variety
  uint8_t theme;           // or LOOK_OWN_THEME
  uint8_t set_theme;       // the settings' theme when it was last taken over
  uint8_t poke, pokes;     // the button that poked last, and how many times in a row
  int8_t dance;            // the arms' side in the groove, -1 or +1
  float poke_t;            // seconds the poke's face has left
  float swap;              // 0, or how far the change to another face has got, 0 .. 1
  float face_t;            // seconds the face has been on show
  float next_calm;         // when the calm face changes
  float hop, hop_v;        // a jump: LEDs, and per second
  float boing, boing_v;    // the stretch after a change
  float sway;              // the dance's lean, radians
  float ink[LED_W * LED_H], accent[LED_W * LED_H];  // the share of each LED the shapes cover: the face, the small things
};

inline void kaomoji_app_start(void *state, uint32_t seed) {
  KaoApp &a = *(KaoApp *)state;
  mascot_begin(a.m);
  mascot_ear_begin(a.ear);
  a.m.rng = seed | 1;
  a.dance = 1, a.next_calm = 8;
}

// One eye, drawn as the left one about its middle. (lx, ly): where it looks, -1 .. 1.
inline void kao_eye(float *l, const KaoPen &p, uint8_t kind, float lx, float ly, float t) {
  switch (kind) {
    case KE_ROUND:  // ◕: a big pupil to the side it looks, the white a crescent
      kao_ring(l, p, 0, 0, 4.5f, 0.9f);
      kao_disc(l, p, -0.7f + 1.2f * lx, 0.9f + 1.2f * ly, 2.5f);
      break;
    case KE_DOT: kao_disc(l, p, 1.5f * lx, 0.5f + 1.2f * ly, 3); break;  // ・
    case KE_SMALL: kao_ring(l, p, 0, -1, 2.9f, 0.9f); break;                // °
    case KE_SPIRAL:  // @, turning
      kao_arc(l, p, 0, 0, 4.3f, 2.5f, 6 * t, 0.85f);
      kao_arc(l, p, 0, 0, 1.7f, 2.2f, 6 * t + 3, 0.85f);
      break;
    case KE_HAPPY: {  // ^
      const float v[] = {-4, 1.5f, 0, -2.5f, 4, 1.5f};
      kao_lines(l, p, v, 3);
      break;
    }
    case KE_SHUT: kao_line(l, p, -4.5f, 0.5f, 4.5f, 0.5f); break;  // －
    case KE_SQUINT: {  // >
      const float v[] = {-3.5f, -3.5f, 3, 0, -3.5f, 3.5f};
      kao_lines(l, p, v, 3);
      break;
    }
    case KE_LINES:  // =
      kao_line(l, p, -4.5f, -1.5f, 4.5f, -1.5f, 0.8f);
      kao_line(l, p, -4.5f, 2, 4.5f, 2, 0.8f);
      break;
    case KE_HEART: {  // ♥, beating
      float s = 1.15f + 0.15f * fmaxf(sinf(t * 8), 0);
      KaoPen q = kao_pen(p, 0, 0, 0, s, s);
      kao_disc(l, q, -1.8f, -1.3f, 2);
      kao_disc(l, q, 1.8f, -1.3f, 2);
      kao_disc(l, q, 0, 0.4f, 2);
      kao_line(l, q, -3.2f, 0, 0, 3.4f, 1.1f);
      kao_line(l, q, 3.2f, 0, 0, 3.4f, 1.1f);
      break;
    }
    case KE_CRY:  // ╥
      kao_line(l, p, -4.5f, -1.5f, 4.5f, -1.5f);
      kao_line(l, p, -1.8f, -1.5f, -1.8f, 3.5f, 0.8f);
      kao_line(l, p, 1.8f, -1.5f, 1.8f, 3.5f, 0.8f);
      break;
    case KE_ANGRY:  // ｀ over an eye
      kao_line(l, p, -4, -4, 4, -0.5f);
      kao_disc(l, p, 0.5f, 2.5f, 1.8f);
      break;
  }
}

inline void kao_mouth(float *l, const KaoPen &p, uint8_t kind) {
  switch (kind) {
    case KM_SMILE: kao_arc(l, p, 0, 0.5f, 4, 1.15f); break;  // ‿
    case KM_FLAT: kao_line(l, p, -3.5f, 5, 3.5f, 5); break;  // _
    case KM_BOX: {  // □
      const float v[] = {-3, 1.5f, 3, 1.5f, 3, 6.5f, -3, 6.5f, -3, 1.5f};
      kao_lines(l, p, v, 5, 0.8f);
      break;
    }
    case KM_OPEN: {  // ▽
      const float v[] = {-3.5f, 1.5f, 3.5f, 1.5f, 0, 6.5f, -3.5f, 1.5f};
      kao_lines(l, p, v, 4, 0.8f);
      break;
    }
    case KM_CAT:  // ω
      kao_arc(l, p, -2.3f, 2.5f, 2.3f, 1.5f, 0, 0.9f);
      kao_arc(l, p, 2.3f, 2.5f, 2.3f, 1.5f, 0, 0.9f);
      break;
    case KM_O: kao_ring(l, p, 0, 4, 1.9f, 0.8f); break;  // 。
    case KM_WAVY: {  // ﹏
      const float v[] = {-4, 4.5f, -2, 2.5f, 0, 4.5f, 2, 2.5f, 4, 4.5f};
      kao_lines(l, p, v, 5, 0.8f);
      break;
    }
    case KM_POUT: {  // ^
      const float v[] = {-3, 5.5f, 0, 2.5f, 3, 5.5f};
      kao_lines(l, p, v, 3, 0.9f);
      break;
    }
  }
}

// Small things, drawn about their middle.
inline void kao_bang(float *l, const KaoPen &p) {  // !
  kao_line(l, p, 0, -5, 0, 0);
  kao_disc(l, p, 0, 3, 1.1f);
}
inline void kao_note(float *l, const KaoPen &p) {  // ♪
  kao_disc(l, p, 0, 0, 1.5f);
  kao_line(l, p, 1.1f, 0, 1.1f, -6, 0.6f);
  kao_line(l, p, 1.1f, -6, 3.5f, -3.8f, 0.6f);
}
inline void kao_zed(float *l, const KaoPen &p, float s) {  // Z
  const float v[] = {-s, -s, s, -s, -s, s, s, s};
  kao_lines(l, p, v, 4, 0.6f);
}
inline void kao_drop(float *l, const KaoPen &p) {
  kao_disc(l, p, 0, 1, 1.5f);
  kao_line(l, p, 0, -2.2f, 0, 0.5f, 0.6f);
}
inline void kao_heart(float *l, const KaoPen &p) {
  kao_disc(l, p, -1.2f, -0.8f, 1.3f);
  kao_disc(l, p, 1.2f, -0.8f, 1.3f);
  kao_line(l, p, -2, 0, 0, 2.2f, 0.8f);
  kao_line(l, p, 2, 0, 0, 2.2f, 0.8f);
}

// The whole face in the pen's frame: brackets, eyes, mouth, arms and the things about it.
// t: seconds it has been on show; now: the mascot's clock.
inline void kao_face(KaoApp &a, const KaoPen &p, const KaoFace &face, float lid, float t, float now) {
  float *ink = a.ink, *acc = a.accent;
  kao_arc(ink, p, 2, 0, 20.5f, 0.55f, MASCOT_PI / 2);  // (
  kao_arc(ink, p, -2, 0, 20.5f, 0.55f, -MASCOT_PI / 2);  // )
  bool blinks = face.eye == KE_ROUND || face.eye == KE_DOT;
  for (int side = -1; side <= 1; side += 2) {
    KaoPen eye = kao_pen(p, 9 * side, -1, 0, -(float)side, blinks && lid > 0.3f ? lid : 1);
    kao_eye(ink, eye, blinks && lid <= 0.3f ? (uint8_t)KE_SHUT : face.eye, -side * a.m.look_x, a.m.look_y, now);
  }
  kao_mouth(ink, p, face.mouth);

  for (int side = -1; side <= 1; side += 2) {  // the arms, raised over the brackets' ends: no room beside them
    float s = (float)side;
    if (face.arms == KA_CHEER || face.arms == KA_FLAIL) {  // ＼ ／, waving, or flailing
      float wave = face.arms == KA_CHEER ? 1.2f * sinf(now * 14 + s) : 2 * sinf(now * 30 + 2 * s);
      kao_line(acc, p, 15.5f * s, -14.5f, 18.5f * s + wave, -21);
      kao_disc(acc, p, 18.8f * s + wave, -22, 1.8f);
    } else if (face.arms == KA_DANCE) {  // ┌ ┌, then ┐ ┐ on the next beat
      const float v[] = {16 * s, -13.5f, 16 * s, -19, 16 * s + 3.5f * a.dance, -19};
      kao_lines(acc, p, v, 3);
    }
  }

  uint16_t x = face.extras;
  if (x & KX_MARKS) {  // !!, popping up
    float pop = fminf(t / 0.12f, 1) * (1 + 0.25f * expf(-8 * t) * sinf(t * 30));
    kao_bang(acc, kao_pen(p, -3, -20, -0.15f, pop, pop));
    kao_bang(acc, kao_pen(p, 3.5f, -20, 0.15f, pop, pop));
  }
  if (x & KX_SWEAT) kao_drop(acc, kao_pen(p, 17, -17 + 5 * fmodf(t * 0.6f, 1), 0, 1.5f, 1.5f, 1 - 0.6f * fmodf(t * 0.6f, 1)));
  if (x & KX_TABLE) {  // ┻━┻, thrown up and over, again and again
    float f = fmodf(t / 1.3f, 1);
    KaoPen table = kao_pen(p, 9 * f, -16 - 16 * f, 6 * f, 1.2f, 1.2f, fminf(1, 5 * (1 - f)));
    kao_line(ink, table, -6, 0, 6, 0);
    kao_line(ink, table, -4.5f, 0, -4.5f, -4, 0.75f);
    kao_line(ink, table, 4.5f, 0, 4.5f, -4, 0.75f);
  }
  for (int k = 0; k < 3; k++) {  // things that rise and fade, a third apart
    if (x & (KX_NOTES | KX_HEARTS | KX_ZZZ)) {
      float f = fmodf(now * (x & KX_ZZZ ? 0.3f : 0.5f) + k / 3.0f, 1), fade = fminf(fminf(1, 6 * f), 3 * (1 - f));
      if (x & KX_NOTES) kao_note(acc, kao_pen(p, -12 + 12 * k + 2 * sinf(6 * f + k), -16 - 20 * f, 0.3f * sinf(5 * f + k), 1, 1, fade));
      if (x & KX_HEARTS) kao_heart(acc, kao_pen(p, -12 + 12 * k + 2 * sinf(6 * f + 2 * k), -14 - 14 * f, 0, 1.3f, 1.3f, fade));
      if (x & KX_ZZZ) kao_zed(acc, kao_pen(p, 8 + 7 * f, -13 - 13 * f, -0.2f, 1, 1, fade), 1.2f + 2.3f * f);
    }
    if (x & KX_SPARKLE) {  // twinkling crosses
      const float at[3][2] = {{-15, -20}, {15, -22}, {0, -27}};
      float s = 3.2f * fmaxf(sinf(now * 5 + 2.1f * k), 0);
      KaoPen q = kao_pen(p, at[k][0], at[k][1]);
      kao_line(acc, q, -s, 0, s, 0, 0.6f);
      kao_line(acc, q, 0, -s, 0, s, 0.6f);
    }
  }
  if (x & KX_Z) kao_zed(acc, kao_pen(p, 14, -16, -0.2f, 1, 1, 0.6f + 0.4f * sinf(now * 2)), 2);
  if (x & KX_TEARS)
    for (int k = 0; k < 4; k++) {  // falling from both eyes
      float f = fmodf(now * 1.1f + k * 0.37f, 1), ex = (k & 1 ? 9 : -9) + (k & 2 ? 1.8f : -1.8f);
      kao_drop(acc, kao_pen(p, ex, 5 + 14 * f, 0, 1, 1, 1 - 0.7f * f));
    }
  if (x & KX_ANGER) {  // the vein that throbs
    float s = 1.6f + 0.25f * sinf(now * 12);
    KaoPen q = kao_pen(p, 14, -17, 0, s, s);
    const float v[4][6] = {{-3, -1, -1, -1, -1, -3}, {1, -3, 1, -1, 3, -1}, {3, 1, 1, 1, 1, 3}, {-1, 3, -1, 1, -3, 1}};
    for (const float *c : v) kao_lines(acc, q, c, 3, 0.55f);
  }
  if (x & KX_BLUSH)
    for (int side = -1; side <= 1; side += 2) kao_line(acc, kao_pen(p, 0, 0, 0, 1, 1, 0.8f), 11 * side - 1.5f, 5.5f, 11 * side + 1.5f, 5.5f, 0.8f);
}

// The layers into light: coverage squared (the eye sees the LEDs' light as brighter than it is).
inline void kao_colours(const KaoApp &a, const BadgeLook &look, uint8_t out[2][3]) {
  if (a.theme < KAO_THEMES) return (void)memcpy(out, KAO_THEME[a.theme], sizeof KAO_THEME[0]);
  look_sixteenths(look.face_rgb, out[0]), look_sixteenths(look.extras_rgb, out[1]);
  for (int i = 0; i < 6; i++) out[i / 3][i % 3] = (uint8_t)((out[i / 3][i % 3] + 8) / 16);
}

inline void kao_show(const KaoApp &a, const uint8_t theme[2][3], float light, BadgeGrb grb) {
  bool rainbow = !(theme[0][0] | theme[0][1] | theme[0][2]);
  memset(grb, 0, sizeof(BadgeGrb));
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) {
      float i = a.ink[y * LED_W + x], c = a.accent[y * LED_W + x];
      if (i <= 0 && c <= 0) continue;
      i *= i * light, c *= c * light;
      float ink[3] = {(float)theme[0][0], (float)theme[0][1], (float)theme[0][2]};
      if (rainbow) {  // the hue runs across and down, and along in time
        float h = 6 * (x * 0.012f + y * 0.008f - a.m.time * 0.08f);
        h -= 6 * floorf(h / 6);
        ink[0] = 14 * mascot_clamp(fabsf(h - 3) - 1, 0, 1), ink[1] = 14 * mascot_clamp(2 - fabsf(h - 2), 0, 1), ink[2] = 14 * mascot_clamp(2 - fabsf(h - 4), 0, 1);
      }
      uint8_t rgb[3];
      for (int k = 0; k < 3; k++) rgb[k] = (uint8_t)fminf(i * ink[k] + c * theme[1][k] + 0.5f, LED_MAX_LEVEL);
      led_set(grb, x, y, rgb);
    }
}

// The name on black, in the colour of the small things. Drawn last, so what rises from the face passes behind it.
inline void kao_name(const char *name, float time, const uint8_t rgb[3], float light, BadgeGrb grb) {
  const uint8_t dark[3] = {0, 0, 0};
  uint8_t c[3];
  badge_colour(light, rgb, c);
  for (int y = 0; y < SAVER_TOP; y++)
    for (int x = 0; x < LED_W; x++) led_set(grb, x, y, saver_name_at(name, time, x, y) ? c : dark);
}

// One face by itself, for other apps: its middle at y, `size` of the full one. Clears the picture.
inline void kao_pose(KaoApp &a, uint8_t face, float y, float size, BadgeFrame &f, BadgeGrb grb) {
  a.m.time += f.dt, a.face_t = face == a.shown ? a.face_t + f.dt : 0, a.shown = face, a.theme = f.look->theme;
  memset(a.ink, 0, sizeof a.ink);
  memset(a.accent, 0, sizeof a.accent);
  KaoPen p = {KAO_X, y + 0.5f * sinf(a.m.time * 1.5f), {size, 0, 0, size * KAO_TALL}, 1};
  kao_face(a, p, KAO_FACES[face], 1, a.face_t, a.m.time);
  uint8_t theme[2][3];
  kao_colours(a, *f.look, theme);
  kao_show(a, theme, f.light, grb);
}

constexpr float KAO_PERK_S = 1.2f;   // the surprise before it is glad to see somebody
constexpr float KAO_COSY_S = 20;     // close for this long: love

// The face for the badges about, or `want` if they do not change it.
inline uint8_t kao_meet_face(const Meet &m, uint8_t mood, uint8_t want) {
  if (mood == MM_PANIC) return want;
  switch (m.event) {
    case MEET_ARRIVED: return m.event_t < KAO_PERK_S ? KF_SHOCK : KF_HAPPY;
    case MEET_HIGH_FIVE: return KF_HAPPY;
    case MEET_LEFT: return KF_SAD;
    case MEET_NONE: break;
  }
  if (mood != MM_CALM || m.nearest == MEET_FAR) return want;
  return m.nearest == MEET_NEAR ? KF_CUTE : m.close_t > KAO_COSY_S ? KF_LOVE : KF_SMILE;
}

inline void kaomoji_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  KaoApp &a = *(KaoApp *)state;
  Mascot &m = a.m;
  bool beat;
  float loud = mascot_listen(a.ear, f.sound, f.sound_n, f.dt, beat);
  if (m.time < 4) loud = 0, beat = false;  // at first the fan is still coming up and the ear finding its level
  mascot_update(m, f.acc[0], f.acc[1], f.acc[2], loud, beat, f.dt);
  float dt = mascot_clamp(f.dt, 0.001f, 0.05f);

  // The buttons.
  if (f.look->theme != a.set_theme) a.theme = a.set_theme = f.look->theme;
  const int themes = f.look->theme == LOOK_OWN_THEME ? LOOK_OWN_THEME + 1 : KAO_THEMES;  // the owner's colours come round too, if they are set
  if (f.pressed & BADGE_MIDDLE) a.theme = (a.theme + 1) % themes, a.hop_v -= 15;
  uint8_t poke = f.pressed & BADGE_TOP ? BADGE_TOP : f.pressed & BADGE_BOTTOM ? BADGE_BOTTOM : 0;
  if (poke) {
    a.pokes = poke == a.poke && a.poke_t > 0 && a.pokes < 9 ? a.pokes + 1 : 1;
    a.poke = poke, a.poke_t = KAO_POKE_S, a.hop_v -= 30;
    m.still = 0;  // wakes it
  }
  a.poke_t = fmaxf(a.poke_t - dt, 0);

  // Which face it wants, and the change to it.
  if (m.time > a.next_calm) a.calm = (a.calm + 1 + (mascot_random(m) < 0.5f)) % 3, a.next_calm = m.time + 6 + 8 * mascot_random(m);
  uint8_t want = m.mood == MM_CALM ? KF_CALM + a.calm : KAO_MOOD_FACE[m.mood];
  if (f.meet) {
    want = kao_meet_face(*f.meet, m.mood, want);
    if (f.meet->event != MEET_NONE) m.still = 0;  // wakes it
  }
  if (a.poke_t > 0) want = a.poke == BADGE_TOP ? (a.pokes >= 3 ? KF_LOVE : KF_HAPPY) : (a.pokes >= 3 ? KF_SAD : KF_GRUMPY);
  a.face_t += dt;
  if (a.swap > 0 || want != a.shown) {
    bool before = a.swap < 0.5f;
    a.swap += dt / KAO_SWAP_S;
    if (before && a.swap >= 0.5f) a.shown = want, a.face_t = 0;
    if (a.swap >= 1) a.swap = 0, a.boing_v += 5;
  }
  if (beat && a.shown == KF_GROOVE) a.dance = (int8_t)-a.dance;

  // Springs: the jump and the stretch.
  for (int n = 0; n < 2; n++) {
    float h = dt / 2, w = 2 * MASCOT_PI * 2.5f;
    a.hop_v += (-w * w * a.hop - 2 * 0.35f * w * a.hop_v) * h, a.hop += a.hop_v * h;
    w = 2 * MASCOT_PI * 4;
    a.boing_v += (-w * w * a.boing - 2 * 0.25f * w * a.boing_v) * h, a.boing += a.boing_v * h;
  }
  a.sway = mascot_ease(a.sway, a.shown == KF_GROOVE ? 0.12f * a.dance : 0, 12, dt);

  // Where the face is: breathing, nodding to the beat, bouncing when happy, and level with the world.
  float bob = 0.5f * sinf(m.time * 1.5f) * (a.shown == KF_ASLEEP ? 2 : 1) + a.hop - 1.8f * m.nod;
  if (a.shown == KF_HAPPY) bob -= 1.5f * fabsf(sinf(a.face_t * 7));
  float squash = sinf(MASCOT_PI * a.swap);
  KaoPen matrix = {KAO_X, KAO_Y + bob, {1, 0, 0, 1}, 1};
  KaoPen face = kao_pen(matrix, 0, 0, m.head + a.sway, (1 + 0.12f * squash) * (1 - 0.4f * a.boing),
                        KAO_TALL * (1 - 0.85f * squash) * (1 + a.boing));
  float lid = m.blink < 1 ? (m.blink < 0.4f ? 1 - m.blink / 0.4f : (m.blink - 0.4f) / 0.6f) : 1;
  memset(a.ink, 0, sizeof a.ink);
  memset(a.accent, 0, sizeof a.accent);
  kao_face(a, face, KAO_FACES[a.shown], lid, a.face_t, m.time);
  uint8_t theme[2][3];
  kao_colours(a, *f.look, theme);
  kao_show(a, theme, f.light, grb);
  kao_name(f.name, m.time, theme[1], f.light, grb);
  if (f.meet && f.meet->event == MEET_HIGH_FIVE) badge_centre(grb, LED_H - 6, f.meet->event_name, theme[1], f.light, f.meet->event_t);
}

constexpr BadgeApp APP_KAOMOJI = {"KAOMOJI", BADGE_SHOW, sizeof(KaoApp), true, kaomoji_app_start, kaomoji_app_frame};
