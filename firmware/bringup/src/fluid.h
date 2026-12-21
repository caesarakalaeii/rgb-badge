// A little fluid for the matrix: particles that carry the water, and a grid
// of one cell per LED on which the water is kept from being squeezed (the
// FLIP method). Gravity comes from the accelerometer, so the surface stays
// level with the world when the badge is tilted. No Arduino dependency:
// test/test_pd.cpp runs it on the host.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "led.h"

// The ESP32-S3 is built for size by default; these loops are worth more.
#pragma GCC push_options
#pragma GCC optimize("O2")

// Cells: the LEDs and a ring of wall around them. Cell (i, j) is LED
// (i - 1, j - 1), seen from the front: x to the right, y down. Lengths are
// in cells, times in seconds.
constexpr int FLUID_NX = LED_W + 2, FLUID_NY = LED_H + 2, FLUID_CELLS = FLUID_NX * FLUID_NY;
constexpr int FLUID_MAX = 2400;        // particles: enough to fill 45 % of the matrix
constexpr float FLUID_R = 0.35f;       // radius of a particle
constexpr float FLUID_REST = 2.1f;     // particles per cell inside water at rest, as the model settles
constexpr float FLUID_FULL = 1.6f;     // particles per cell from which an LED shows full brightness
constexpr float FLUID_DT = 1 / 60.0f;  // a step at 60 frames a second
constexpr float FLUID_G = 330;         // cells per s^2 at 1 g: a tank two metres high, seen small
constexpr int FLUID_PRESSURE_ITERS = 30, FLUID_PUSH_ITERS = 2;
constexpr float FLUID_RELAX = 1.9f;    // over-relaxation of the pressure solver
constexpr float FLUID_FLIP = 0.9f;     // share of FLIP against PIC: lively against calm
constexpr float FLUID_DRIFT = 30;      // how hard crowded cells push outwards
constexpr float FLUID_DRAG = 0.6f;     // share of its speed the water loses per second: calms the sloshing
constexpr float FLUID_FLAT = 0.2f;     // gravity in the matrix's plane below this (in g): the badge lies flat
constexpr float FLUID_FAST_SPEED = 60; // cells per second from which water shows its fast colour

// Colours of water at rest and of fast water: green, red, blue, of 255.
// Nothing above 16: more is blinding at arm's length.
constexpr uint8_t FLUID_SLOW[3] = {3, 0, 16}, FLUID_FAST[3] = {14, 8, 16};

// To find a particle's neighbours: a second grid, of cells just wider than
// a particle.
constexpr float FLUID_HASH_INV = 1 / (2.2f * FLUID_R);
constexpr int FLUID_HX = (int)(FLUID_NX * FLUID_HASH_INV) + 1, FLUID_HY = (int)(FLUID_NY * FLUID_HASH_INV) + 1;

enum : uint8_t { FLUID_AIR, FLUID_WATER, FLUID_WALL };

struct Fluid {
  int n;
  float px[FLUID_MAX], py[FLUID_MAX], pu[FLUID_MAX], pv[FLUID_MAX];  // particles: place and velocity
  // Velocities on the cells' faces: u[c] through the left face of cell c,
  // v[c] through its top face. c = i * FLUID_NY + j.
  float u[FLUID_CELLS], v[FLUID_CELLS], prev_u[FLUID_CELLS], prev_v[FLUID_CELLS], weight[FLUID_CELLS];
  float density[FLUID_CELLS];  // particles per cell, smoothed
  uint8_t type[FLUID_CELLS];
  int16_t first[FLUID_HX * FLUID_HY + 1], ids[FLUID_MAX];
  uint32_t rng;
};

inline bool fluid_wall(int i, int j) { return i <= 0 || i >= FLUID_NX - 1 || j <= 0 || j >= FLUID_NY - 1; }
inline float fluid_clamp(float x, float lo, float hi) { return x >= lo ? (x <= hi ? x : hi) : lo; }  // lo for a NaN

// 1 / sqrt(x) within 0.2 %, without the division and the square root that
// the ESP32's floating point unit lacks.
inline float fluid_rsqrt(float x) {
  uint32_t bits;
  memcpy(&bits, &x, 4);
  bits = 0x5f3759df - (bits >> 1);
  float y;
  memcpy(&y, &bits, 4);
  return y * (1.5f - 0.5f * x * y * y);
}

inline void fluid_clear(Fluid &f) {
  memset(&f, 0, sizeof f);
  f.rng = 2463534242u;
  for (int i = 0; i < FLUID_NX; i++)
    for (int j = 0; j < FLUID_NY; j++) f.type[i * FLUID_NY + j] = fluid_wall(i, j) ? FLUID_WALL : FLUID_AIR;
}

inline float fluid_random(Fluid &f) {  // xorshift32, 0 to 1
  f.rng ^= f.rng << 13;
  f.rng ^= f.rng >> 17;
  f.rng ^= f.rng << 5;
  return (f.rng >> 8) / 16777216.0f;
}

inline bool fluid_add(Fluid &f, float x, float y, float u, float v) {
  if (f.n >= FLUID_MAX) return false;
  f.px[f.n] = fluid_clamp(x, 1 + FLUID_R, FLUID_NX - 1 - FLUID_R);
  f.py[f.n] = fluid_clamp(y, 1 + FLUID_R, FLUID_NY - 1 - FLUID_R);
  f.pu[f.n] = u;
  f.pv[f.n++] = v;
  return true;
}

inline void fluid_remove(Fluid &f, int i) {
  int last = --f.n;
  f.px[i] = f.px[last], f.py[i] = f.py[last], f.pu[i] = f.pu[last], f.pv[i] = f.pv[last];
}

// Particles that overlap are moved apart, half the overlap each.
inline void fluid_push_apart(Fluid &f) {
  auto cell = [&](int i) { return (int)(f.px[i] * FLUID_HASH_INV) * FLUID_HY + (int)(f.py[i] * FLUID_HASH_INV); };
  memset(f.first, 0, sizeof f.first);
  for (int i = 0; i < f.n; i++) f.first[cell(i)]++;
  for (int c = 0, sum = 0; c <= FLUID_HX * FLUID_HY; c++) sum += f.first[c], f.first[c] = sum;
  for (int i = 0; i < f.n; i++) f.ids[--f.first[cell(i)]] = i;  // first[c] .. first[c + 1]: the particles of cell c
  const float min_dist = 2 * FLUID_R;
  for (int iter = 0; iter < FLUID_PUSH_ITERS; iter++)
    for (int i = 0; i < f.n; i++) {
      int hx = (int)(f.px[i] * FLUID_HASH_INV), hy = (int)(f.py[i] * FLUID_HASH_INV);
      for (int x = hx > 0 ? hx - 1 : 0; x <= hx + 1 && x < FLUID_HX; x++)
        for (int y = hy > 0 ? hy - 1 : 0; y <= hy + 1 && y < FLUID_HY; y++)
          for (int k = f.first[x * FLUID_HY + y]; k < f.first[x * FLUID_HY + y + 1]; k++) {
            int other = f.ids[k];
            float dx = f.px[other] - f.px[i], dy = f.py[other] - f.py[i], d2 = dx * dx + dy * dy;
            if (other == i || d2 > min_dist * min_dist || d2 == 0) continue;
            float s = 0.5f * (min_dist * fluid_rsqrt(d2) - 1);  // half the overlap, as a share of the distance
            f.px[i] -= dx * s, f.py[i] -= dy * s;
            f.px[other] += dx * s, f.py[other] += dy * s;
          }
    }
}

// Velocities from the particles to the grid's faces (to_grid) or, after the
// pressure step, back: each particle takes the grid's velocity (PIC) mixed
// with its own plus the grid's change (FLIP).
inline void fluid_transfer(Fluid &f, bool to_grid) {
  const int n = FLUID_NY;
  if (to_grid) {
    memcpy(f.prev_u, f.u, sizeof f.u);
    memcpy(f.prev_v, f.v, sizeof f.v);
    memset(f.u, 0, sizeof f.u), memset(f.v, 0, sizeof f.v);
    for (int c = 0; c < FLUID_CELLS; c++)
      if (f.type[c] == FLUID_WATER) f.type[c] = FLUID_AIR;
    for (int i = 0; i < f.n; i++) f.type[(int)f.px[i] * n + (int)f.py[i]] = FLUID_WATER;  // particles stay off the wall cells
  }
  for (int part = 0; part < 2; part++) {
    float *grid = part ? f.v : f.u, *prev = part ? f.prev_v : f.prev_u, *weight = f.weight, *vel = part ? f.pv : f.pu;
    if (to_grid) memset(f.weight, 0, sizeof f.weight);
    float dx = part ? 0.5f : 0, dy = part ? 0 : 0.5f;  // where in its cell a face's velocity sits
    int back = part ? 1 : n;                           // to the cell on the other side of the face
    for (int i = 0; i < f.n; i++) {
      float x = f.px[i] - dx, y = f.py[i] - dy;
      int x0 = (int)x, y0 = (int)y;
      float tx = x - x0, ty = y - y0;
      int c[4] = {x0 * n + y0, (x0 + 1) * n + y0, (x0 + 1) * n + y0 + 1, x0 * n + y0 + 1};
      float w[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), tx * ty, (1 - tx) * ty};
      if (to_grid) {
        for (int k = 0; k < 4; k++) grid[c[k]] += vel[i] * w[k], weight[c[k]] += w[k];
        continue;
      }
      float sum = 0, pic = 0, change = 0;
      for (int k = 0; k < 4; k++) {
        if (f.type[c[k]] == FLUID_AIR && f.type[c[k] - back] == FLUID_AIR) continue;  // a face between air cells holds nothing
        sum += w[k], pic += w[k] * grid[c[k]], change += w[k] * (grid[c[k]] - prev[c[k]]);
      }
      if (sum <= 0) continue;
      float inv = sum > 0.999f ? 1 : 1 / sum;  // inside the water all four faces count
      vel[i] = (1 - FLUID_FLIP) * pic * inv + FLUID_FLIP * (vel[i] + change * inv);
    }
    if (!to_grid) continue;
    for (int c = 0; c < FLUID_CELLS; c++)
      if (weight[c] > 0) grid[c] /= weight[c];
    for (int c = back; c < FLUID_CELLS; c++)  // nothing flows through a wall
      if (f.type[c] == FLUID_WALL || f.type[c - back] == FLUID_WALL) grid[c] = 0;
  }
}

inline void fluid_density(Fluid &f) {
  const int n = FLUID_NY;
  memset(f.density, 0, sizeof f.density);
  for (int i = 0; i < f.n; i++) {
    float x = f.px[i] - 0.5f, y = f.py[i] - 0.5f;
    int x0 = (int)x, y0 = (int)y;
    float tx = x - x0, ty = y - y0;
    f.density[x0 * n + y0] += (1 - tx) * (1 - ty);
    f.density[(x0 + 1) * n + y0] += tx * (1 - ty);
    f.density[(x0 + 1) * n + y0 + 1] += tx * ty;
    f.density[x0 * n + y0 + 1] += (1 - tx) * ty;
  }
}

// Makes as much flow out of every water cell as into it (Gauss-Seidel), and
// a little more out of cells that hold too many particles.
inline void fluid_pressure(Fluid &f) {
  const int n = FLUID_NY;
  memcpy(f.prev_u, f.u, sizeof f.u);
  memcpy(f.prev_v, f.v, sizeof f.v);
  // By the number of a cell's sides that are not wall; only the ring is wall.
  static const float relax[5] = {0, FLUID_RELAX, FLUID_RELAX / 2, FLUID_RELAX / 3, FLUID_RELAX / 4};
  for (int iter = 0; iter < FLUID_PRESSURE_ITERS; iter++)
    for (int i = 1; i < FLUID_NX - 1; i++) {
      bool left = i > 1, right = i < FLUID_NX - 2;
      for (int j = 1; j < FLUID_NY - 1; j++) {
        int c = i * n + j;
        if (f.type[c] != FLUID_WATER) continue;
        bool top = j > 1, bottom = j < FLUID_NY - 2;
        float out = f.u[c + n] - f.u[c] + f.v[c + 1] - f.v[c];
        if (f.density[c] > FLUID_REST) out -= FLUID_DRIFT * (f.density[c] - FLUID_REST);
        float p = -out * relax[left + right + top + bottom];
        if (left) f.u[c] -= p;
        if (right) f.u[c + n] += p;
        if (top) f.v[c] -= p;
        if (bottom) f.v[c + 1] += p;
      }
    }
}

// A step of dt seconds under gravity (gx, gy) in g.
inline void fluid_step(Fluid &f, float gx, float gy, float dt = FLUID_DT) {
  const float lo = 1 + FLUID_R, hi_x = FLUID_NX - 1 - FLUID_R, hi_y = FLUID_NY - 1 - FLUID_R;
  for (int i = 0; i < f.n; i++) {
    f.pu[i] = (f.pu[i] + gx * FLUID_G * dt) * (1 - FLUID_DRAG * dt);
    f.pv[i] = (f.pv[i] + gy * FLUID_G * dt) * (1 - FLUID_DRAG * dt);
    // Clamped so that the neighbour grid's index stays in range, whatever the speed.
    f.px[i] = fluid_clamp(f.px[i] + f.pu[i] * dt, lo, hi_x);
    f.py[i] = fluid_clamp(f.py[i] + f.pv[i] * dt, lo, hi_y);
  }
  fluid_push_apart(f);
  for (int i = 0; i < f.n; i++) {  // the walls stop what has reached them
    if (f.px[i] <= lo || f.px[i] >= hi_x) f.px[i] = fluid_clamp(f.px[i], lo, hi_x), f.pu[i] = 0;
    if (f.py[i] <= lo || f.py[i] >= hi_y) f.py[i] = fluid_clamp(f.py[i], lo, hi_y), f.pv[i] = 0;
  }
  fluid_transfer(f, true);
  fluid_density(f);
  fluid_pressure(f);
  fluid_transfer(f, false);
}

// Which way is down for filling and draining, as a unit vector: gravity,
// or the matrix's bottom edge when the badge lies flat.
inline void fluid_down(float gx, float gy, float &dx, float &dy) {
  float len = sqrtf(gx * gx + gy * gy);
  dx = len < FLUID_FLAT ? 0 : gx / len;
  dy = len < FLUID_FLAT ? 1 : gy / len;
}

// Where the matrix's edge lies in direction (dx, dy) from its centre.
inline void fluid_edge(float dx, float dy, float &x, float &y) {
  float t = fminf((FLUID_NX - 2) / 2.0f / fmaxf(fabsf(dx), 1e-6f), (FLUID_NY - 2) / 2.0f / fmaxf(fabsf(dy), 1e-6f));
  x = FLUID_NX / 2.0f + dx * t;
  y = FLUID_NY / 2.0f + dy * t;
}

// Up to `count` new particles at the edge that is up, already falling.
// Returns how many there was room for.
inline int fluid_pour(Fluid &f, float gx, float gy, int count) {
  float dx, dy, x, y;
  int added = 0;
  fluid_down(gx, gy, dx, dy);
  fluid_edge(-dx, -dy, x, y);
  while (added < count && fluid_add(f, x + 4 * fluid_random(f) - 2, y + 4 * fluid_random(f) - 2, dx * 20, dy * 20)) added++;
  return added;
}

// Takes up to `count` particles out where the edge is down: the ones
// nearest to that point, so that a last film on a level floor goes too.
// Returns how many.
inline int fluid_drain(Fluid &f, float gx, float gy, int count) {
  float dx, dy, x, y;
  int removed = 0;
  fluid_down(gx, gy, dx, dy);
  fluid_edge(dx, dy, x, y);
  for (; removed < count && f.n; removed++) {
    int nearest = 0;
    float least = 1e9f;
    for (int i = 0; i < f.n; i++) {
      float d2 = (f.px[i] - x) * (f.px[i] - x) + (f.py[i] - y) * (f.py[i] - y);
      if (d2 < least) least = d2, nearest = i;
    }
    fluid_remove(f, nearest);
  }
  return removed;
}

// The frame: each LED as bright as its cell is full, from FLUID_SLOW to
// FLUID_FAST by the energy of the water moving in it, times scale, but
// never above LED_MAX_LEVEL.
inline void fluid_render(const Fluid &f, uint8_t grb[LANES][LANE_LEDS * 3], float scale = 1) {
  const int n = FLUID_NY;
  for (int i = 1; i < FLUID_NX - 1; i++)
    for (int j = 1; j < FLUID_NY - 1; j++) {
      int c = i * n + j;
      float full = fminf(f.density[c] * (1 / FLUID_FULL), 1);
      float u = (f.u[c] + f.u[c + n]) * 0.5f, v = (f.v[c] + f.v[c + 1]) * 0.5f;
      float fast = f.type[c] == FLUID_WATER ? fminf((u * u + v * v) * (1 / (FLUID_FAST_SPEED * FLUID_FAST_SPEED)), 1) : 0;
      uint8_t *led = led_pixel(grb, i - 1, j - 1);
      for (int k = 0; k < 3; k++) led[k] = (uint8_t)fminf(scale * full * (FLUID_SLOW[k] + (FLUID_FAST[k] - FLUID_SLOW[k]) * fast) + 0.5f, LED_MAX_LEVEL);
    }
}

// The most the fluid can add to the rail's current: every LED showing fast water.
inline double fluid_max_amps() {
  return LED_W * LED_H * (FLUID_FAST[0] + FLUID_FAST[1] + FLUID_FAST[2]) * LED_MA_PER_COLOUR / 255 / 1000;
}

#pragma GCC pop_options
