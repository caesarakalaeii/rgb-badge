// The mascot: Caesar's character as a bust on the matrix, alive. The body
// is fixed to the badge; the head turns on a springy neck to stay level with
// the world, the goggles swing on their strap, a hand grabs the frame when
// the badge goes too far over, and the face (eyes, brows, mouth) is drawn
// from a few numbers that glide from one expression to the next. No Arduino
// dependency: test/test_pd.cpp and host/mascot_preview.cpp run it on the
// host. The artwork is in mascot_art.h.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "led.h"
#include "mascot_art.h"

#pragma GCC push_options
#pragma GCC optimize("O2")

// Everything is drawn on a canvas of three points per LED each way, one
// colour number per point, and averaged down at the end: that lets parts
// turn, and move by less than an LED.
constexpr int MASCOT_SUB = 3;
constexpr int MASCOT_CW = LED_W * MASCOT_SUB, MASCOT_CH = LED_H * MASCOT_SUB;
constexpr float MASCOT_PI = 3.14159265f;

// Where things are. On the matrix, in LEDs:
constexpr float MASCOT_NECK_X = 19.5f, MASCOT_NECK_Y = 49.5f;  // the joint the head turns on
constexpr float MASCOT_SHOULDER_X = 12.5f, MASCOT_SHOULDER_Y = 56;  // from the neck, to either side
constexpr float MASCOT_GRIP_Y = 45;                            // where a hand holds the frame's side
// In the head's texels (see host/mascot_art.py for a picture with a grid):
constexpr float MASCOT_HEAD_PX = 36, MASCOT_HEAD_PY = 80;      // the joint
constexpr float MASCOT_EYE[2][4] = {{31, 47.5f, 9.5f, 6.5f}, {58.5f, 49.5f, 6, 6.5f}};  // centre x, y, half width, half height
constexpr float MASCOT_BROW[2][4] = {{20, 38.5f, 41, 37}, {65.5f, 39.5f, 53, 38}};  // outer end x, y, inner end x, y
constexpr float MASCOT_MOUTH_X = 45.5f, MASCOT_MOUTH_Y = 70.5f, MASCOT_MOUTH_W = 7.5f;
// In the body's texels (one per LED): the joint.
constexpr float MASCOT_TORSO_PX = 13, MASCOT_TORSO_PY = 1.5f;

// How it moves.
constexpr float MASCOT_NECK_MAX = 0.87f;   // radians the head can turn against the body (50 degrees)
constexpr float MASCOT_HEAD_HZ = 2.2f, MASCOT_HEAD_DAMP = 0.5f;        // the neck's spring: a little overshoot
constexpr float MASCOT_GOGGLE_HZ = 1.5f, MASCOT_GOGGLE_DAMP = 0.1f;    // the goggles: they keep swinging
constexpr float MASCOT_SHAKE_G = 0.4f;     // change of acceleration between two frames that counts as shaking
constexpr float MASCOT_STILL_G = 0.03f;    // below this it lies still
constexpr float MASCOT_DROWSY_S = 25, MASCOT_ASLEEP_S = 45;

// A part's own coordinates on the canvas: its pivot (px, py) lands on
// (ox, oy), turned clockwise by the angle, k canvas points per unit.
struct MascotView {
  float ox, oy, px, py, c, s, k;
};
inline MascotView mascot_view(float ox, float oy, float px, float py, float angle, float k) {
  return {ox, oy, px, py, cosf(angle), sinf(angle), k};
}

// Paints the part's rectangle (x0, y0) .. (x1, y1): colour(x, y) says which
// colour number a point of the part has, 0 for none.
template <class Colour>
inline void mascot_paint(uint8_t *canvas, const MascotView &v, float x0, float y0, float x1, float y1, Colour colour) {
  float lo_x = 1e9f, hi_x = -1e9f, lo_y = 1e9f, hi_y = -1e9f;
  for (int corner = 0; corner < 4; corner++) {
    float dx = (corner & 1 ? x1 : x0) - v.px, dy = (corner & 2 ? y1 : y0) - v.py;
    float cx = v.ox + v.k * (v.c * dx - v.s * dy), cy = v.oy + v.k * (v.s * dx + v.c * dy);
    lo_x = fminf(lo_x, cx), hi_x = fmaxf(hi_x, cx), lo_y = fminf(lo_y, cy), hi_y = fmaxf(hi_y, cy);
  }
  if (!(hi_x >= 0 && lo_x < MASCOT_CW && hi_y >= 0 && lo_y < MASCOT_CH)) return;
  int ax = lo_x > 0 ? (int)lo_x : 0, bx = hi_x < MASCOT_CW - 1 ? (int)hi_x : MASCOT_CW - 1;
  int ay = lo_y > 0 ? (int)lo_y : 0, by = hi_y < MASCOT_CH - 1 ? (int)hi_y : MASCOT_CH - 1;
  float inv = 1 / v.k, step_x = v.c * inv, step_y = -v.s * inv;
  for (int cy = ay; cy <= by; cy++) {
    float dx = (ax + 0.5f - v.ox) * inv, dy = (cy + 0.5f - v.oy) * inv;
    float x = v.px + v.c * dx + v.s * dy, y = v.py - v.s * dx + v.c * dy;
    uint8_t *row = canvas + cy * MASCOT_CW;
    for (int cx = ax; cx <= bx; cx++, x += step_x, y += step_y)
      if (x >= x0 && x < x1 && y >= y0 && y < y1) {
        uint8_t c = colour(x, y);
        if (c) row[cx] = c;
      }
  }
}

// A line from (x0, y0) to (x1, y1) with round ends, r thick each way.
inline void mascot_line(uint8_t *canvas, const MascotView &v, float x0, float y0, float x1, float y1, float r, uint8_t c) {
  float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy + 1e-6f;
  mascot_paint(canvas, v, fminf(x0, x1) - r, fminf(y0, y1) - r, fmaxf(x0, x1) + r, fmaxf(y0, y1) + r, [&](float x, float y) {
    float t = ((x - x0) * dx + (y - y0) * dy) / len2;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    float ex = x - x0 - t * dx, ey = y - y0 - t * dy;
    return ex * ex + ey * ey < r * r ? c : (uint8_t)0;
  });
}

// The face in numbers. eye: 0 shut, 1 open, 1.5 wide. brow: +1 raised, -1
// lowered. worry: +1 inner ends up, -1 inner ends down (angry). mouth: 0
// shut .. 1 wide open. smile: +1 corners up, -1 down. teeth: 0 .. 1 shown.
// pupil: size of the iris, 1 as usual.
struct MascotFace {
  float eye, brow, worry, mouth, smile, teeth, pupil;
};
enum : uint8_t { MM_CALM, MM_SHOCK, MM_STRAIN, MM_PANIC, MM_DIZZY, MM_GROOVE, MM_DROWSY, MM_ASLEEP, MM_COUNT };
constexpr MascotFace MASCOT_FACES[MM_COUNT] = {
    {1, 0, 0, 0, 0.5f, 0, 1},              // calm: the sheet's smirk
    {1.5f, 1, 0.3f, 1, 0, 0.6f, 0.75f},    // shock: the sheet's "!!"
    {0.85f, -0.4f, 0.9f, 0.4f, -0.6f, 1, 1},  // strain: holding on, teeth gritted
    {1.45f, 0.8f, 1, 0.85f, -0.3f, 0.7f, 0.7f},  // panic: upside down
    {0.7f, 0.3f, 0.6f, 0.3f, -0.2f, 0, 1.1f},  // dizzy
    {0.75f, 0.5f, 0, 0.55f, 1, 0.8f, 1},   // groove: music
    {0.4f, -0.5f, 0.2f, 0, 0, 0, 1},       // drowsy: the sheet's "12 hr shift"
    {0, -0.3f, 0.3f, 0.15f, 0, 0, 1},      // asleep
};

// Small things that fly about: sweat drops, the fright's "!!", a sleeper's z.
enum : uint8_t { MB_NONE, MB_DROP, MB_MARK, MB_ZED };
struct MascotBit {
  float x, y, vx, vy, age, life;  // in LEDs and seconds
  uint8_t kind;
};

struct Mascot {
  float time;
  float tilt;                    // of the badge, radians: 0 upright, positive with its right edge down
  float flat;                    // 0 held up .. 1 lying flat
  float head, head_speed;        // the head against the body, radians (clockwise) and per second
  float goggles, goggles_speed;  // the goggles against the body
  float strain;                  // 0 at ease .. 1 hanging upside down
  float hand;                    // 0 away .. 1 gripping the frame
  int hand_side;                 // -1 the left edge, +1 the right
  MascotFace face;
  float look_x, look_y;          // where the eyes point, -1 .. 1
  float blink, next_blink;       // a blink's progress 0 .. 1 (1: none), and when the next one starts
  float glance_x, glance_y, next_glance;
  float shock, dizzy, shaken;    // seconds left of a fright and of being dizzy; seconds shaken so far
  float still, motion;           // seconds it has lain still; how hard it is being moved, in g
  float groove, nod;             // 0 .. 1 how much music there is; what is left of a beat's nod
  float loud;                    // the sound's level, 0 .. 1, as given
  float last[3];                 // the last acceleration
  float next_bit;
  MascotBit bits[12];
  uint32_t rng;
  uint8_t mood;
};

inline float mascot_random(Mascot &m) {  // xorshift32, 0 to 1
  m.rng ^= m.rng << 13;
  m.rng ^= m.rng >> 17;
  m.rng ^= m.rng << 5;
  return (m.rng >> 8) / 16777216.0f;
}
inline float mascot_wrap(float a) {  // an angle as -pi .. pi
  while (a > MASCOT_PI) a -= 2 * MASCOT_PI;
  while (a < -MASCOT_PI) a += 2 * MASCOT_PI;
  return a;
}
inline float mascot_clamp(float x, float lo, float hi) { return x >= lo ? (x <= hi ? x : hi) : lo; }
inline float mascot_ease(float from, float to, float rate, float dt) { return from + (to - from) * (1 - expf(-rate * dt)); }

inline void mascot_begin(Mascot &m) {
  memset(&m, 0, sizeof m);
  m.rng = 88172645u;
  m.face = MASCOT_FACES[MM_CALM];
  m.blink = 1;
  m.next_blink = 2;
  m.next_glance = 1.5f;
  m.hand_side = 1;
  m.last[1] = 1;
}

inline void mascot_bit(Mascot &m, uint8_t kind, float x, float y, float vx, float vy, float life) {
  for (MascotBit &b : m.bits)
    if (b.kind == MB_NONE) {
      b = {x, y, vx, vy, 0, life, kind};
      return;
    }
}

// dt seconds pass. (gx, gy, gz): acceleration in g as the matrix sees it, x
// to the right, y down, z out of the back. loud: the sound's level, 0 none
// .. 1 very loud. beat: a beat of music fell in this step.
inline void mascot_update(Mascot &m, float gx, float gy, float gz, float loud, bool beat, float dt) {
  dt = mascot_clamp(dt, 0.001f, 0.05f);
  m.time += dt;

  // How it is held, and how hard it is being moved.
  float plane = sqrtf(gx * gx + gy * gy);
  m.flat = mascot_ease(m.flat, mascot_clamp((0.45f - plane) * 4, 0, 1), 4, dt);
  if (plane > 0.15f) m.tilt += mascot_wrap(atan2f(gx, gy) - m.tilt) * (1 - expf(-25 * dt));
  m.tilt = mascot_wrap(m.tilt);
  float change = sqrtf((gx - m.last[0]) * (gx - m.last[0]) + (gy - m.last[1]) * (gy - m.last[1]) + (gz - m.last[2]) * (gz - m.last[2]));
  m.last[0] = gx, m.last[1] = gy, m.last[2] = gz;
  m.motion = fmaxf(m.motion * expf(-dt / 0.25f), change);
  bool asleep = m.still > MASCOT_ASLEEP_S;
  if (m.motion < MASCOT_STILL_G && loud < 0.3f) {
    m.still += dt;
  } else if (m.motion > 2.5f * MASCOT_STILL_G || loud > 0.5f) {
    if (asleep) m.shock = 0.9f;  // woken with a start
    m.still = 0;
  }
  if (change > MASCOT_SHAKE_G) {
    if (m.shaken == 0) m.shock = 1.0f;
    m.shaken += dt + 0.05f;
  } else if (m.shaken > 0 && m.motion < MASCOT_SHAKE_G / 2) {
    if (m.shaken > 1.2f) m.dizzy = 2.5f;
    m.shaken = 0;
  }
  if (loud > m.loud + 0.45f && m.groove < 0.3f) m.shock = fmaxf(m.shock, 0.8f);  // a bang
  m.loud = loud;
  if (beat) m.groove = fminf(m.groove + 0.3f, 1), m.nod = 1;
  m.groove = fmaxf(m.groove - 0.22f * dt, 0);
  m.nod = mascot_ease(m.nod, 0, 9, dt);

  // The head wants to be level with the world, as far as the neck lets it.
  float upright = 1 - m.flat;
  float want = mascot_clamp(-m.tilt * upright, -MASCOT_NECK_MAX, MASCOT_NECK_MAX);
  float over = fabsf(m.tilt) * upright - MASCOT_NECK_MAX;
  m.strain = mascot_ease(m.strain, mascot_clamp(over / (MASCOT_PI - MASCOT_NECK_MAX - 0.5f), 0, 1), 8, dt);
  want += 0.035f * sinf(m.time * 0.8f) + 0.02f * sinf(m.time * 2.3f + 1);  // never quite still
  if (m.dizzy > 0) want += 0.25f * sinf(m.time * 5);
  if (m.still > MASCOT_ASLEEP_S) want += 0.3f + 0.04f * sinf(m.time * 1.5f);  // the head has dropped to one side
  for (int n = 0; n < 2; n++) {  // two half steps keep the springs steady at low frame rates
    float h = dt / 2, w = 2 * MASCOT_PI * MASCOT_HEAD_HZ;
    m.head_speed += (w * w * (want - m.head) - 2 * MASCOT_HEAD_DAMP * w * m.head_speed) * h;
    m.head += m.head_speed * h;
    // The goggles hang where gravity pulls them, about their strap.
    w = 2 * MASCOT_PI * MASCOT_GOGGLE_HZ;
    float pull = fmaxf(plane, 0.05f);
    m.goggles_speed += (-w * w * pull * sinf(m.goggles + m.tilt * upright) - 2 * MASCOT_GOGGLE_DAMP * w * m.goggles_speed) * h;
    m.goggles = mascot_wrap(m.goggles + m.goggles_speed * h);
  }

  // A hand takes hold of the frame's upper side when it gets too steep.
  if (m.strain > 0.12f && m.hand < 0.05f) m.hand_side = m.tilt > 0 ? -1 : 1;
  m.hand = mascot_ease(m.hand, m.strain > 0.12f ? 1 : m.strain < 0.04f ? 0 : m.hand, m.strain > 0.12f ? 14 : 6, dt);

  // The mood, by what matters most.
  m.shock = fmaxf(m.shock - dt, 0), m.dizzy = fmaxf(m.dizzy - dt, 0);
  uint8_t mood = m.shock > 0 ? MM_SHOCK : m.strain > 0.55f ? MM_PANIC : m.strain > 0.1f ? MM_STRAIN : m.dizzy > 0 ? MM_DIZZY
               : m.groove > 0.35f ? MM_GROOVE : m.still > MASCOT_ASLEEP_S ? MM_ASLEEP : m.still > MASCOT_DROWSY_S ? MM_DROWSY : MM_CALM;
  if (mood == MM_SHOCK && m.mood != MM_SHOCK) {  // the "!!" pops up beside the head
    float ux = -sinf(m.tilt) * upright, uy = -cosf(m.tilt) * upright - m.flat;  // up, as the world has it
    mascot_bit(m, MB_MARK, MASCOT_NECK_X + 21 * ux - 13 * uy, MASCOT_NECK_Y + 21 * uy + 13 * ux, 0, 0, 0.9f);
  }
  m.mood = mood;
  const MascotFace &to = MASCOT_FACES[mood];
  float rate = mood == MM_SHOCK ? 30 : mood == MM_ASLEEP || mood == MM_DROWSY ? 2.5f : 10;
  m.face.eye = mascot_ease(m.face.eye, to.eye, rate, dt), m.face.brow = mascot_ease(m.face.brow, to.brow, rate, dt);
  m.face.worry = mascot_ease(m.face.worry, to.worry, rate, dt), m.face.mouth = mascot_ease(m.face.mouth, to.mouth, rate, dt);
  m.face.smile = mascot_ease(m.face.smile, to.smile, rate, dt), m.face.teeth = mascot_ease(m.face.teeth, to.teeth, rate, dt);
  m.face.pupil = mascot_ease(m.face.pupil, to.pupil, rate, dt);

  // Blinks, and glances to the side.
  if (m.blink < 1) m.blink = fminf(m.blink + dt / 0.2f, 1);
  if (m.time > m.next_blink) m.blink = 0, m.next_blink = m.time + (mascot_random(m) < 0.15f ? 0.3f : 2.2f + 4 * mascot_random(m));
  if (m.time > m.next_glance) {
    bool away = mascot_random(m) < 0.45f;
    m.glance_x = away ? 1.6f * mascot_random(m) - 0.8f : 0, m.glance_y = away ? 0.8f * mascot_random(m) - 0.4f : 0;
    m.next_glance = m.time + 0.7f + 3 * mascot_random(m);
  }
  float lx = m.glance_x + mascot_clamp(m.tilt * upright, -0.6f, 0.6f), ly = m.glance_y;  // it looks where it might slide
  if (mood == MM_SHOCK || mood == MM_PANIC) lx = ly = 0;
  if (mood == MM_STRAIN) lx = -0.7f * m.hand_side, ly = -0.3f;                          // at the hand that holds
  if (mood == MM_DIZZY) lx = 0.7f * cosf(m.time * 9), ly = 0.5f * sinf(m.time * 9);     // round and round
  if (mood == MM_DROWSY) ly = 0.5f;
  m.look_x = mascot_ease(m.look_x, mascot_clamp(lx, -1, 1), 22, dt), m.look_y = mascot_ease(m.look_y, mascot_clamp(ly, -1, 1), 22, dt);

  // Drops of sweat fall, a sleeper's z rise: by the world's up and down.
  float down_x = plane > 0.15f ? gx / plane : 0, down_y = plane > 0.15f ? gy / plane : 1;
  if (m.time > m.next_bit && (m.strain > 0.2f || mood == MM_ASLEEP)) {
    float hx = MASCOT_NECK_X + 16 * sinf(m.head), hy = MASCOT_NECK_Y - 16 * cosf(m.head);  // about the forehead
    if (mood == MM_ASLEEP) mascot_bit(m, MB_ZED, hx - 9 * down_y - 6 * down_x, hy + 9 * down_x - 6 * down_y, -3.5f * down_x, -3.5f * down_y, 3.2f), m.next_bit = m.time + 1.7f;
    else mascot_bit(m, MB_DROP, hx + 18 * mascot_random(m) - 9, hy + 6 * mascot_random(m) - 3, 0, 0, 1.2f), m.next_bit = m.time + 0.35f + 0.5f * (1 - m.strain);
  }
  for (MascotBit &b : m.bits) {
    if (b.kind == MB_NONE) continue;
    if (b.kind == MB_DROP) b.vx += 70 * down_x * dt, b.vy += 70 * down_y * dt;
    b.x += b.vx * dt, b.y += b.vy * dt, b.age += dt;
    if (b.age > b.life) b.kind = MB_NONE;
  }
}

// One eye, about its centre: half width rx, half height ry. The far eye is
// narrower, and so is its iris. Lines are two texels thick: thinner ones
// fade when the canvas is averaged down.
inline uint8_t mascot_eye(float x, float y, float rx, float ry, float open, float lx, float ly, float pupil) {
  if (open < 0.12f)  // shut: a lash line, bowed
    return fabsf(x) < rx && fabsf(y - 2 * (1 - x * x / (rx * rx)) + 0.5f) < 1.5f ? MC_DARK : MC_NONE;
  float h = ry * (open > 1 ? 1 + 0.7f * (open - 1) : 1);                 // wide eyes are taller
  float e = x * x / (rx * rx) + y * y / (h * h);
  float lid = -h + 1.75f * h * (1 - (open < 1 ? open : 1));              // the upper lid's edge
  if (e <= 1 && y < lid) return y > lid - 2.6f ? MC_DARK : MC_NONE;                  // the lid's edge
  if (e > 1) return e < 1.75f && y < 0.15f * h && y > lid - 2.6f ? MC_DARK : MC_NONE;  // the rim over the upper half
  float r = fminf(5 * pupil, h * 0.98f), narrow = rx < 9.5f ? rx / 9.5f + 0.15f : 1;
  float ix = (x - lx * (rx - r * narrow) * 0.85f) / narrow, iy = y - ly * h * 0.4f - (h - ry) * 0.2f, d2 = ix * ix + iy * iy;
  if ((ix + 0.4f * r) * (ix + 0.4f * r) + (iy + 0.4f * r) * (iy + 0.4f * r) < 1.6f) return MC_WHITE;  // the glint
  return d2 < 0.2f * r * r ? MC_PUPIL : d2 < r * r ? MC_IRIS : MC_WHITE;
}

// The mouth, about its middle. Shut it is a lip line, bowed by the smile and
// a little higher at one corner (the smirk); open, a dark hole with teeth
// above and the tongue below, lips around it.
inline uint8_t mascot_mouth(float x, float y, const MascotFace &f) {
  float t = x / MASCOT_MOUTH_W;
  if (f.mouth < 0.08f) {  // a dark line, the lower lip under it
    float line = -2.4f * f.smile * t * t - 0.9f * f.smile * t + 0.8f * f.smile;
    return fabsf(t) > 1 ? MC_NONE : fabsf(y - line) < 0.9f ? MC_MOUTH : y > line && y < line + 2.7f && fabsf(t) < 0.75f ? MC_LIP : MC_NONE;
  }
  float rx = MASCOT_MOUTH_W * (0.7f + 0.3f * f.mouth + 0.15f * fabsf(f.smile)), ry = 1.2f + 6.5f * f.mouth;
  float cy = 0.55f * ry + 1.5f * f.smile * (1 - t * t);     // hangs from the moustache; a smile lifts the corners
  float e = x * x / (rx * rx) + (y - cy) * (y - cy) / (ry * ry);
  if (e > 1.5f) return MC_NONE;
  if (e > 1) return MC_SKIN;                                 // lips
  if (y - cy < -ry + 2.6f * f.teeth) return MC_WHITE;        // upper teeth
  if (f.teeth > 0.85f && f.mouth < 0.6f) return fabsf(y - cy) < 0.6f ? MC_DARK : MC_WHITE;  // gritted
  float ty = (y - cy - 0.55f * ry) / (0.6f * ry), tx = x / (0.65f * rx);
  return tx * tx + ty * ty < 1 ? MC_LIP : MC_MOUTH;          // tongue
}

// Goggles on their strap, about the point they hang from.
inline uint8_t mascot_goggles(float x, float y) {
  float ax = fabsf(x) - 11.5f, dy = y - 17, d2 = ax * ax + dy * dy;
  if (d2 < 60) return (ax + 2.5f) * (ax + 2.5f) + (dy + 3) * (dy + 3) < 3.5f ? MC_WHITE : MC_LENS;  // lens with a glint
  if (d2 < 105) return MC_FRAME;
  if (fabsf(dy) < 2.2f && fabsf(x) < 4) return MC_FRAME;     // bridge
  float sx = fabsf(x) - 5, t = mascot_clamp((sx * 11 + y * 10) / 221, 0, 1), ex = sx - 11 * t, ey = y - 10 * t;
  return ex * ex + ey * ey < 2.2f ? MC_FRAME : MC_NONE;      // strap
}

// The whole of it onto the canvas (MASCOT_CW by MASCOT_CH colour numbers).
inline void mascot_draw(const Mascot &m, uint8_t *canvas) {
  memset(canvas, MC_NONE, MASCOT_CW * MASCOT_CH);
  float breath = 0.32f * sinf(m.time * 1.5f) * (1 + 2 * m.strain) + 1.3f * m.nod;  // LEDs up and down
  float nx = MASCOT_NECK_X * MASCOT_SUB, ny = (MASCOT_NECK_Y + breath) * MASCOT_SUB;
  mascot_paint(canvas, mascot_view(nx, ny, MASCOT_TORSO_PX, MASCOT_TORSO_PY, 0, MASCOT_SUB), 0, 0, MASCOT_TORSO_W, MASCOT_TORSO_H,
               [](float x, float y) { return MASCOT_TORSO[(int)y * MASCOT_TORSO_W + (int)x]; });
  MascotView goggles = mascot_view(nx + 4, ny + 2, 0, 0, m.goggles, 1);
  bool flipped = fabsf(m.goggles) > 1.9f;  // thrown over the face
  if (!flipped) mascot_paint(canvas, goggles, -23, -2, 23, 29, mascot_goggles);

  MascotView head = mascot_view(nx, ny, MASCOT_HEAD_PX, MASCOT_HEAD_PY, m.head + 0.12f * m.nod, 1);
  mascot_paint(canvas, head, 0, 0, MASCOT_HEAD_W, MASCOT_HEAD_H, [](float x, float y) { return MASCOT_HEAD[(int)y * MASCOT_HEAD_W + (int)x]; });
  const MascotFace &f = m.face;
  float lid = m.blink < 1 ? (m.blink < 0.4f ? 1 - m.blink / 0.4f : (m.blink - 0.4f) / 0.6f) : 1;
  for (int side = 0; side < 2; side++) {
    const float *e = MASCOT_EYE[side], *b = MASCOT_BROW[side];
    float open = f.eye * lid, lx = m.look_x, ly = m.look_y, pupil = f.pupil;
    mascot_paint(canvas, head, e[0] - e[2] - 2, e[1] - 1.5f * e[3] - 3, e[0] + e[2] + 2, e[1] + 1.5f * e[3] + 2,
                 [&](float x, float y) { return mascot_eye(x - e[0], y - e[1], e[2], e[3], open, lx, ly, pupil); });
    float lift = 3.8f * f.brow + (f.eye > 1 ? 2.5f * (f.eye - 1) : 0);
    mascot_line(canvas, head, b[0], b[1] - lift + 1.6f * f.worry, b[2], b[3] - lift - 3 * f.worry, 2.3f, MC_DARK);
  }
  mascot_paint(canvas, head, MASCOT_MOUTH_X - 13, MASCOT_MOUTH_Y - 5, MASCOT_MOUTH_X + 13, MASCOT_MOUTH_Y + 17,
               [&](float x, float y) { return mascot_mouth(x - MASCOT_MOUTH_X, y - MASCOT_MOUTH_Y, f); });
  if (flipped) mascot_paint(canvas, goggles, -23, -2, 23, 29, mascot_goggles);

  if (m.hand > 0.02f) {  // the arm comes up from the shoulder, the fist closes on the frame's side
    MascotView flat = mascot_view(0, 0, 0, 0, 0, MASCOT_SUB);  // in LEDs
    float reach = m.hand * m.hand * (3 - 2 * m.hand);
    float sx = MASCOT_NECK_X + m.hand_side * MASCOT_SHOULDER_X, sy = MASCOT_SHOULDER_Y + breath;
    float gx = m.hand_side < 0 ? 2 : LED_W - 2;
    float hx = sx + (gx - sx) * reach, hy = sy + 9 + (MASCOT_GRIP_Y - sy - 9) * reach;
    float cx = hx + 0.25f * (sx - hx), cy = hy + 2 + 0.25f * (sy + 4 - hy - 2);  // where the cuff begins
    auto fist = [&](float grow, uint8_t skin, uint8_t gap) {
      mascot_paint(canvas, flat, hx - 3.2f - grow, hy - 3.6f - grow, hx + 3.2f + grow, hy + 3.6f + grow, [&](float x, float y) {
        float ux = (x - hx) / (3 + grow), uy = (y - hy) / (3.4f + grow);
        if (ux * ux * ux * ux + uy * uy * uy * uy > 1) return (uint8_t)MC_NONE;
        float finger = (y - hy + 3.4f) / 1.7f;                // four fingers, one above the other
        return finger - floorf(finger) < 0.25f && (x - hx) * m.hand_side > -1.5f ? gap : skin;
      });
    };
    mascot_line(canvas, flat, sx, sy + 4, hx, hy + 2, 2.9f, MC_BLACK);
    fist(0.7f, MC_BLACK, MC_BLACK);
    mascot_line(canvas, flat, sx, sy + 4, hx, hy + 2, 2.3f, MC_SHIRT);
    mascot_line(canvas, flat, cx, cy, hx, hy + 2, 2.4f, MC_STRIPE);
    fist(0, MC_SKIN, MC_SHADE);
  }

  for (const MascotBit &b : m.bits) {
    float pop = b.age < 0.12f ? b.age / 0.12f * 1.25f : b.age < 0.2f ? 1.25f - (b.age - 0.12f) * 3 : 1;
    MascotView up = mascot_view(b.x * MASCOT_SUB, b.y * MASCOT_SUB, 0, 0, -m.tilt * (1 - m.flat), b.kind == MB_ZED ? 1.3f + 0.5f * b.age : pop);
    if (b.kind == MB_DROP) mascot_paint(canvas, up, -1.3f, -2.4f, 1.3f, 2.4f, [](float x, float y) { return x * x / 1.7f + y * y / 5.5f < 1 ? MC_DROP : MC_NONE; });
    if (b.kind == MB_MARK)
      for (int n = 0; n < 2; n++) {
        float ox = n ? 5.5f : -3, lean = n ? 0.9f : -0.9f;
        mascot_line(canvas, up, ox + lean * 2, -11, ox, -2.5f, 1.9f, MC_MARK);
        mascot_line(canvas, up, ox - lean * 0.6f, 3, ox - lean * 0.6f, 3.1f, 1.9f, MC_MARK);
      }
    if (b.kind == MB_ZED)
      mascot_paint(canvas, up, -3, -3, 3, 3, [](float x, float y) {
        return y < -1.8f || y > 1.8f || fabsf(x + y) < 0.85f ? MC_ZED : MC_NONE;
      });
  }
}

// Listening. The fan is loud at the microphone and steady, so everything is
// judged against a level that follows the quiet moments.
struct MascotEar {
  float dc, low, quiet_db, bass, since_beat;
};
inline void mascot_ear_begin(MascotEar &e) { e = {0, 0, 0, 1e-9f, 1}; }

// n samples of full scale 1, taken at 16 kHz over dt seconds. Returns the
// loudness, 0 for what has been usual .. 1 for 30 dB above it, and says
// whether a beat fell: bass well above what it has been.
inline float mascot_listen(MascotEar &e, const float *samples, int n, float dt, bool &beat) {
  beat = false;
  e.since_beat += dt;
  if (n <= 0) return 0;
  float all = 0, bass = 0;
  for (int i = 0; i < n; i++) {
    e.dc += 0.002f * (samples[i] - e.dc);
    float x = samples[i] - e.dc;
    e.low += 0.06f * (x - e.low);  // what lies below about 150 Hz
    all += x * x, bass += e.low * e.low;
  }
  all /= n, bass /= n;
  float db = 10 * log10f(all + 1e-12f);
  // Down to a quieter level at once; up to a louder one within a second or
  // two, so a fan that starts, or music that stays, becomes the new quiet.
  e.quiet_db = db < e.quiet_db ? e.quiet_db + (db - e.quiet_db) * fminf(4 * dt, 1) : e.quiet_db + fmaxf(1.5f * (db - e.quiet_db), 3) * dt;
  if (bass > 2.2f * e.bass && db > e.quiet_db + 6 && e.since_beat > 0.25f) beat = true, e.since_beat = 0;
  e.bass += (bass - e.bass) * fminf(dt / 0.6f, 1);
  return mascot_clamp((db - e.quiet_db - 5) / 25, 0, 1);
}

// How the canvas becomes light: brightness 0 .. 1 of LED_MAX_LEVEL, a gamma
// curve (the LEDs' light is linear in the number, the eye is not), and a
// fixed dither pattern that stands in for the levels the LEDs lack.
struct MascotLook {
  uint16_t level[256];  // for a colour of 0 .. 255: the LED's level times 256
  bool dither;
};
inline void mascot_look(MascotLook &look, float brightness, float gamma, bool dither) {
  for (int v = 0; v < 256; v++) look.level[v] = (uint16_t)(powf(v / 255.0f, gamma) * brightness * LED_MAX_LEVEL * 256 + 0.5f);
  look.dither = dither;
}

// The canvas, averaged over each LED's points, into a frame. glow: 0 .. 1,
// how bright the goggles' lenses are.
inline void mascot_show(const uint8_t *canvas, const MascotLook &look, float glow, uint8_t grb[LANES][LANE_LEDS * 3]) {
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  uint8_t palette[MC_COUNT][3];
  memcpy(palette, MASCOT_PALETTE, sizeof palette);
  for (int c = 0; c < 3; c++) palette[MC_LENS][c] = (uint8_t)(MASCOT_PALETTE[MC_LENS][c] * (0.45f + 0.55f * glow));
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) {
      int sum[3] = {0, 0, 0};
      for (int sy = 0; sy < MASCOT_SUB; sy++) {
        const uint8_t *p = canvas + (y * MASCOT_SUB + sy) * MASCOT_CW + x * MASCOT_SUB;
        for (int sx = 0; sx < MASCOT_SUB; sx++) sum[0] += palette[p[sx]][0], sum[1] += palette[p[sx]][1], sum[2] += palette[p[sx]][2];
      }
      uint8_t rgb[3];
      int add = look.dither ? bayer[y & 3][x & 3] * 16 + 8 : 128;
      for (int c = 0; c < 3; c++) rgb[c] = (uint8_t)((look.level[sum[c] * 7282 >> 16] + add) >> 8);
      led_set(grb, x, y, rgb);
    }
}

// The most the mascot can add to the rail's current: every LED white at full brightness.
inline double mascot_max_amps() { return LED_W * LED_H * 3 * LED_MAX_LEVEL * LED_MA_PER_COLOUR / 255 / 1000; }

#pragma GCC pop_options
